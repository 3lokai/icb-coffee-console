#include "coffee_collection.h"
#include "ascii_fold.h"
#include "bags.h"
#include "brand.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/idf_additions.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

// Shelf and freezer are the user's active bags, as in the mobile app; search is the ICB catalogue, and Add puts a new bag on the shelf.
#define SEARCH_API "https://api.indiancoffeebeans.com/v1/console/coffees"
#define BAGS_API "https://api.indiancoffeebeans.com/v1/console/bags"
#define OLD_SERVER (-2) // no freezer view: it answered with shelf bags
#define PSRAM (MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)
typedef enum { SHELF, FREEZER, SEARCH, ADD } operation_t;
typedef struct {operation_t op; unsigned page; char query[81],id[37],bag[37];} job_t; // bag: the new bag's id, for ADD
typedef struct {char id[37],name[121],sub[160];} item_t;
typedef struct {int status,count;bool more;operation_t op;item_t items[BAGS_MAX];} result_t;
static QueueHandle_t jobs,results;
static lv_obj_t *home_screen,*collection,*keyboard_screen,*list,*status,*search_box,*prev_btn,*next_btn,*shelf_btn,*freezer_btn,*search_btn;
static job_t current;
static result_t visible;
static bool busy,ready,added,abandoned; // abandoned: left while loading; its result is dropped
static char body[8192]; // accessed by worker only
static size_t used;
static bool overflow;

static bool token_read(char out[65])
{
    nvs_handle_t n;
    if(nvs_open("icb_account",NVS_READONLY,&n)!=ESP_OK)return false;
    size_t len=65;esp_err_t e=nvs_get_str(n,"token",out,&len);nvs_close(n);
    return e==ESP_OK&&strlen(out)==64&&strspn(out,"0123456789abcdef")==64;
}
static esp_err_t receive(esp_http_client_event_t *e)
{
    if(e->event_id==HTTP_EVENT_ON_DATA&&e->data_len>0){
        if((size_t)e->data_len>=sizeof(body)-used){overflow=true;return ESP_FAIL;}
        memcpy(body+used,e->data,e->data_len);used+=e->data_len;body[used]=0;
    }
    return ESP_OK;
}
static void encode(const char *in,char *out)
{
    const char *hex="0123456789ABCDEF";
    while(*in){unsigned char c=*in++;if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))*out++=c;
        else {*out++='%';*out++=hex[c>>4];*out++=hex[c&15];}}
    *out=0;
}
static void copy_ascii(char *dst,size_t cap,const cJSON *v)
{
    if(!cJSON_IsString(v)){*dst=0;return;}
    ascii_fold(dst,cap,v->valuestring);
}
static void new_uuid(char out[37])
{
    uint8_t b[16];esp_fill_random(b,sizeof(b));
    b[6]=(b[6]&0x0f)|0x40;b[8]=(b[8]&0x3f)|0x80; // version 4
    char *o=out;
    for(int i=0;i<16;++i)o+=sprintf(o,"%s%02x",i==4||i==6||i==8||i==10?"-":"",b[i]);
}
static void read_bags(result_t *r)
{
    bag_list_t *l=heap_caps_malloc(sizeof(*l),PSRAM);
    if(!l||bags_interpret(200,body,l)!=BAGS_OK){r->status=-1;free(l);return;}
    r->more=l->more;
    for(int i=0;i<l->count;++i){
        const bag_t *b=&l->items[i];item_t *v=&r->items[r->count++];
        if(r->op==FREEZER&&strcmp(b->storage,"freezer")){r->status=OLD_SERVER;r->count=0;break;}
        snprintf(v->id,sizeof(v->id),"%s",b->id);snprintf(v->name,sizeof(v->name),"%s",b->name);
        bags_subline(b,v->sub,sizeof(v->sub));
    }
    free(l);
}
static void run_job(const job_t *j,result_t *r)
{
    memset(r,0,sizeof(*r));r->op=j->op;
    char token[65]={0};if(!token_read(token)){r->status=401;return;}
    char url[400],encoded[244],payload[120],auth[80];
    encode(j->query,encoded);
    if(j->op==ADD)snprintf(url,sizeof(url),"%s",BAGS_API);
    else if(j->op==SEARCH)snprintf(url,sizeof(url),SEARCH_API "?mode=search&page=%u&q=%s",j->page,encoded);
    else snprintf(url,sizeof(url),BAGS_API "?view=%s&limit=%d",j->op==FREEZER?"freezer":"shelf",BAGS_MAX);
    esp_http_client_config_t cfg={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=8000,.disable_auto_redirect=true,.event_handler=receive,.method=j->op==ADD?HTTP_METHOD_POST:HTTP_METHOD_GET,.buffer_size=1024};
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c){r->status=-1;return;}
    snprintf(auth,sizeof(auth),"Bearer %s",token);memset(token,0,sizeof(token));
    esp_http_client_set_header(c,"Authorization",auth);
    if(j->op==ADD){snprintf(payload,sizeof(payload),"{\"id\":\"%s\",\"coffee_id\":\"%s\"}",j->bag,j->id);esp_http_client_set_header(c,"Content-Type","application/json");esp_http_client_set_post_field(c,payload,strlen(payload));}
    used=0;overflow=false;body[0]=0;
    r->status=esp_http_client_perform(c)==ESP_OK&&!overflow?esp_http_client_get_status_code(c):-1;
    esp_http_client_cleanup(c);memset(auth,0,sizeof(auth));
    if(r->status!=200)return;
    if(j->op==SHELF||j->op==FREEZER){read_bags(r);memset(body,0,used);return;}
    cJSON *root=cJSON_Parse(body);
    if(j->op==ADD){if(!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"saved")))r->status=-1;}
    else{
        const cJSON *arr=cJSON_GetObjectItemCaseSensitive(root,"items");
        if(!cJSON_IsArray(arr))r->status=-1;
        else {
            r->more=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"more"));
            const cJSON *v;
            cJSON_ArrayForEach(v,arr){
                if(r->count==BAGS_MAX)break;
                item_t *i=&r->items[r->count];
                copy_ascii(i->id,sizeof(i->id),cJSON_GetObjectItemCaseSensitive(v,"id"));
                copy_ascii(i->name,sizeof(i->name),cJSON_GetObjectItemCaseSensitive(v,"name"));
                copy_ascii(i->sub,sizeof(i->sub),cJSON_GetObjectItemCaseSensitive(v,"roaster"));
                if(strlen(i->id)==36&&strspn(i->id,"0123456789abcdef-")==36&&i->name[0])++r->count;
            }
        }
    }
    cJSON_Delete(root);memset(body,0,used);
}
static void worker(void *arg)
{
    job_t j;result_t *r=arg;
    while(xQueueReceive(jobs,&j,portMAX_DELAY)==pdTRUE){run_job(&j,r);xQueueOverwrite(results,r);}
}
static lv_obj_t *text(lv_obj_t *p,int x,int y,int w,int h,const lv_font_t *font,const char *s)
{
    lv_obj_t *l=lv_label_create(p);lv_obj_set_pos(l,x,y);lv_obj_set_size(l,w,h);
    lv_obj_set_style_text_font(l,font,0);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_label_set_text(l,s);return l;
}
static lv_obj_t *button(lv_obj_t *p,int x,int y,int w,int h,const char *s,lv_event_cb_t cb,void *arg)
{
    lv_obj_t *b=lv_button_create(p);brand_outline(b);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);
    lv_obj_t *l=lv_label_create(b);lv_obj_set_style_text_font(l,&icb_small_20,0);lv_label_set_text(l,s);
    lv_obj_center(l);lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,arg);return b;
}
static void mark_tab(lv_obj_t *b,bool on){lv_obj_set_style_border_color(b,lv_color_hex(on?C_ACCENT:C_HAIRLINE),0);}
static void controls(void)
{
    bool paged=current.op==SEARCH; // bags come as one page
    lv_obj_set_state(shelf_btn,LV_STATE_DISABLED,busy);lv_obj_set_state(freezer_btn,LV_STATE_DISABLED,busy);
    mark_tab(shelf_btn,current.op==SHELF);mark_tab(freezer_btn,current.op==FREEZER);mark_tab(search_btn,paged);
    lv_obj_set_state(search_btn,LV_STATE_DISABLED,busy);
    lv_obj_set_state(prev_btn,LV_STATE_DISABLED,busy||current.page==0);
    lv_obj_set_state(next_btn,LV_STATE_DISABLED,busy||!visible.more);
    lv_obj_set_flag(prev_btn,LV_OBJ_FLAG_HIDDEN,!paged);lv_obj_set_flag(next_btn,LV_OBJ_FLAG_HIDDEN,!paged);
    lv_obj_set_height(list,paged?206:276);
}
static void enqueue(job_t j)
{
    if(busy)return;
    if(!ready||xQueueSend(jobs,&j,0)!=pdTRUE){lv_label_set_text(status,"Coffee service unavailable");return;}
    busy=true;lv_label_set_text(status,j.op==ADD?"Saving coffee...":"Loading coffees...");controls();
}
static bool added_ok;
static void add_clicked(lv_event_t *e)
{
    if(busy||current.op!=SEARCH)return;
    unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(i>=(unsigned)visible.count)return;
    static char coffee[37],bag[37]; // trying the same coffee again after an error reuses the bag id, so it can't be added twice
    if(added_ok||strcmp(coffee,visible.items[i].id)){snprintf(coffee,sizeof(coffee),"%s",visible.items[i].id);new_uuid(bag);added_ok=false;}
    job_t j={.op=ADD};snprintf(j.id,sizeof(j.id),"%s",coffee);snprintf(j.bag,sizeof(j.bag),"%s",bag);enqueue(j);
}
static void draw_results(void)
{
    lv_obj_clean(list);
    if(!visible.count){lv_obj_t *l=lv_label_create(list);lv_label_set_text(l,current.op==SHELF?"Nothing on your shelf yet. Search ICB to add a bag.":current.op==FREEZER?"Nothing in your freezer.":"No matching coffee. Try another name or roaster.");return;}
    for(int i=0;i<visible.count;++i){
        item_t *v=&visible.items[i];
        lv_obj_t *row=lv_obj_create(list);lv_obj_remove_style_all(row);lv_obj_set_size(row,736,76);
        lv_obj_set_style_bg_color(row,lv_color_hex(C_SURFACE),0);lv_obj_set_style_bg_opa(row,LV_OPA_COVER,0);
        lv_obj_set_style_radius(row,10,0);lv_obj_remove_flag(row,LV_OBJ_FLAG_SCROLLABLE);
        text(row,12,6, current.op==SEARCH?555:702,36,&icb_ui_28,v->name);
        text(row,12,43, current.op==SEARCH?555:702,28,&icb_small_20,v->sub);
        if(current.op==SEARCH){
            lv_obj_t *b=button(row,592,10,130,56,"Add",add_clicked,(void *)(uintptr_t)i);
            lv_obj_set_state(b,LV_STATE_DISABLED,busy);
        }
    }
}
static void tick(lv_timer_t *t)
{
    (void)t;
    if(!results||xQueueReceive(results,&visible,0)!=pdTRUE)return;
    busy=false;
    if(visible.op==ADD&&visible.status==200)added_ok=true;
    if(abandoned){ // the user left; if they're back, load what they came for
        abandoned=false;memset(&visible,0,sizeof(visible));
        if(lv_screen_active()==collection)enqueue(current);
        return;
    }
    if(visible.status!=200){
        lv_obj_clean(list);lv_label_set_text(status,visible.status==401?"Link your ICB account in Settings first.":visible.status==429?"Too many requests. Try again shortly.":visible.status==OLD_SERVER?"The freezer list isn't available from ICB yet.":"Could not connect or save. Try again.");
        visible.more=false;visible.count=0;controls();return;
    }
    if(visible.op==ADD){added=true;current=(job_t){.op=SHELF};enqueue(current);return;}
    lv_label_set_text(status,added?"Added to your shelf":current.op==SEARCH?"Search results - tap Add to put a bag on your shelf":
        visible.more?"Your most recent bags. See the rest in the ICB app.":current.op==FREEZER?"In your freezer":"On your shelf");added=false;
    draw_results();controls();
}
static void go_home(lv_event_t *e){(void)e;abandoned=busy;added=false;lv_obj_clean(list);memset(&visible,0,sizeof(visible));lv_screen_load(home_screen);}
static void show_bags(lv_event_t *e){if(busy)return;current=(job_t){.op=(operation_t)(uintptr_t)lv_event_get_user_data(e)};lv_obj_clean(list);enqueue(current);}
static void open_collection(lv_event_t *e)
{
    (void)e;lv_screen_load(collection);current=(job_t){.op=SHELF};lv_obj_clean(list);
    if(busy){lv_label_set_text(status,"Loading coffees...");controls();} // tick() loads the shelf when the old request ends
    else enqueue(current);
}
static void keyboard(lv_event_t *e){(void)e;if(!busy){lv_textarea_set_text(search_box,current.op==SEARCH?current.query:"");lv_screen_load(keyboard_screen);}}
static void search_cancel(lv_event_t *e){(void)e;lv_screen_load(collection);}
static void search_submit(lv_event_t *e)
{
    (void)e;const char *q=lv_textarea_get_text(search_box);
    if(strlen(q)<2)return;
    current=(job_t){.op=SEARCH};snprintf(current.query,sizeof(current.query),"%s",q);
    lv_screen_load(collection);lv_obj_clean(list);enqueue(current);
}
static void page(lv_event_t *e)
{
    if(busy)return;
    if(lv_event_get_user_data(e)){if(!visible.more)return;++current.page;}
    else {if(!current.page)return;--current.page;}
    lv_obj_clean(list);enqueue(current);
}
void coffee_collection_build(lv_obj_t *home)
{
    home_screen=home;
    collection=lv_obj_create(NULL);lv_obj_set_style_pad_all(collection,0,0);lv_obj_remove_flag(collection,LV_OBJ_FLAG_SCROLLABLE);
    keyboard_screen=lv_obj_create(NULL);lv_obj_set_style_pad_all(keyboard_screen,0,0);lv_obj_remove_flag(keyboard_screen,LV_OBJ_FLAG_SCROLLABLE);
    button(collection,20,36,136,54,"Back",go_home,NULL);
    text(collection,174,42,420,48,&icb_title_36,"Your coffees");
    shelf_btn=button(collection,20,100,180,54,"Shelf",show_bags,(void *)SHELF);
    freezer_btn=button(collection,214,100,180,54,"Freezer",show_bags,(void *)FREEZER);
    search_btn=button(collection,408,100,200,54,"Search ICB",keyboard,NULL);
    status=text(collection,24,162,752,28,&icb_small_20,"");
    list=lv_obj_create(collection);lv_obj_remove_style_all(list);lv_obj_set_pos(list,24,194);lv_obj_set_size(list,752,196);
    lv_obj_set_flex_flow(list,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(list,8,0);lv_obj_set_scroll_dir(list,LV_DIR_VER);
    prev_btn=button(collection,24,408,170,56,"Previous",page,NULL);next_btn=button(collection,606,408,170,56,"Next",page,(void *)1);
    button(keyboard_screen,20,36,136,54,"Back",search_cancel,NULL);
    text(keyboard_screen,174,42,420,48,&icb_title_36,"Find a coffee");
    button(keyboard_screen,620,36,156,54,"Search",search_submit,NULL);
    search_box=lv_textarea_create(keyboard_screen);lv_obj_set_pos(search_box,24,108);lv_obj_set_size(search_box,752,90);
    lv_textarea_set_one_line(search_box,true);lv_textarea_set_max_length(search_box,80);
    lv_textarea_set_placeholder_text(search_box,"Coffee or roaster name");brand_keyboard(keyboard_screen,search_box,262);
    button(home,24,302,356,64,"Your coffees",open_collection,NULL);
    jobs=xQueueCreate(1,sizeof(job_t));results=xQueueCreateWithCaps(1,sizeof(result_t),PSRAM);
    result_t *scratch=heap_caps_malloc(sizeof(result_t),PSRAM);
    ready=jobs&&results&&scratch&&xTaskCreate(worker,"coffee_collection",8192,scratch,3,NULL)==pdPASS;
    lv_timer_create(tick,200,NULL);
}
