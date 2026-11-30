#ifdef ICB_ENABLE_ACCOUNT
#include "coffee_collection.h"
#include "ascii_fold.h"
#include "brand.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#define API "https://www.indiancoffeebeans.com/api/console/coffees"
typedef enum { MINE, SEARCH, ADD } operation_t;
typedef struct {operation_t op; unsigned page; char query[81],id[37];} job_t;
typedef struct {char id[37],name[121],roaster[81];} item_t;
typedef struct {int status,count;bool more;operation_t op;item_t items[8];} result_t;
static QueueHandle_t jobs,results;
static lv_obj_t *home_screen,*collection,*keyboard_screen,*list,*status,*search_box,*prev_btn,*next_btn,*mine_btn,*search_btn,*back_btn;
static job_t current;
static result_t visible;
static bool busy,ready,added;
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
static void run_job(const job_t *j,result_t *r)
{
    memset(r,0,sizeof(*r));r->op=j->op;
    char token[65]={0};if(!token_read(token)){r->status=401;return;}
    char url[400],encoded[244],payload[80],auth[80];
    encode(j->query,encoded);
    if(j->op==ADD)snprintf(url,sizeof(url),"%s",API);
    else snprintf(url,sizeof(url),API "?mode=%s&page=%u&q=%s",j->op==MINE?"mine":"search",j->page,encoded);
    esp_http_client_config_t cfg={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=8000,.disable_auto_redirect=true,.event_handler=receive,.method=j->op==ADD?HTTP_METHOD_POST:HTTP_METHOD_GET,.buffer_size=1024};
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c){r->status=-1;return;}
    snprintf(auth,sizeof(auth),"Bearer %s",token);memset(token,0,sizeof(token));
    esp_http_client_set_header(c,"Authorization",auth);
    if(j->op==ADD){snprintf(payload,sizeof(payload),"{\"coffee_id\":\"%s\"}",j->id);esp_http_client_set_header(c,"Content-Type","application/json");esp_http_client_set_post_field(c,payload,strlen(payload));}
    used=0;overflow=false;body[0]=0;
    r->status=esp_http_client_perform(c)==ESP_OK&&!overflow?esp_http_client_get_status_code(c):-1;
    esp_http_client_cleanup(c);memset(auth,0,sizeof(auth));
    if(r->status!=200)return;
    cJSON *root=cJSON_Parse(body);
    if(j->op==ADD){if(!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"saved")))r->status=-1;}
    else{
        const cJSON *arr=cJSON_GetObjectItemCaseSensitive(root,"items");
        if(!cJSON_IsArray(arr))r->status=-1;
        else {
            r->more=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"more"));
            const cJSON *v;
            cJSON_ArrayForEach(v,arr){
                if(r->count==8)break;
                item_t *i=&r->items[r->count];
                copy_ascii(i->id,sizeof(i->id),cJSON_GetObjectItemCaseSensitive(v,"id"));
                copy_ascii(i->name,sizeof(i->name),cJSON_GetObjectItemCaseSensitive(v,"name"));
                copy_ascii(i->roaster,sizeof(i->roaster),cJSON_GetObjectItemCaseSensitive(v,"roaster"));
                if(strlen(i->id)==36&&strspn(i->id,"0123456789abcdef-")==36&&i->name[0])++r->count;
            }
        }
    }
    cJSON_Delete(root);memset(body,0,used);
}
static void worker(void *arg)
{
    (void)arg;
    job_t j;static result_t r;
    while(xQueueReceive(jobs,&j,portMAX_DELAY)==pdTRUE){run_job(&j,&r);xQueueOverwrite(results,&r);}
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
static void controls(void)
{
    lv_obj_set_state(mine_btn,LV_STATE_DISABLED,busy);
    lv_obj_set_state(search_btn,LV_STATE_DISABLED,busy);
    lv_obj_set_state(prev_btn,LV_STATE_DISABLED,busy||current.page==0);
    lv_obj_set_state(next_btn,LV_STATE_DISABLED,busy||!visible.more);
    lv_obj_set_state(back_btn,LV_STATE_DISABLED,busy);
}
static void enqueue(job_t j)
{
    if(busy)return;
    if(!ready||xQueueSend(jobs,&j,0)!=pdTRUE){lv_label_set_text(status,"Coffee service unavailable");return;}
    busy=true;lv_label_set_text(status,j.op==ADD?"Saving coffee...":"Loading coffees...");controls();
}
static void add_clicked(lv_event_t *e)
{
    if(busy||current.op!=SEARCH)return;
    unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(i>=(unsigned)visible.count)return;
    job_t j={.op=ADD};snprintf(j.id,sizeof(j.id),"%s",visible.items[i].id);enqueue(j);
}
static void draw_results(void)
{
    lv_obj_clean(list);
    if(!visible.count){lv_obj_t *l=lv_label_create(list);lv_label_set_text(l,current.op==MINE?"No saved coffees yet. Search ICB to add one.":"No matching coffee. Try another name or roaster.");return;}
    for(int i=0;i<visible.count;++i){
        item_t *v=&visible.items[i];
        lv_obj_t *row=lv_obj_create(list);lv_obj_remove_style_all(row);lv_obj_set_size(row,736,76);
        lv_obj_set_style_bg_color(row,lv_color_hex(C_SURFACE),0);lv_obj_set_style_bg_opa(row,LV_OPA_COVER,0);
        lv_obj_set_style_radius(row,10,0);lv_obj_remove_flag(row,LV_OBJ_FLAG_SCROLLABLE);
        text(row,12,8, current.op==SEARCH?555:702,32,&icb_ui_28,v->name);
        text(row,12,43, current.op==SEARCH?555:702,28,&icb_small_20,v->roaster);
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
    if(visible.status!=200){
        lv_obj_clean(list);lv_label_set_text(status,visible.status==401?"Link your ICB account in Settings first.":visible.status==429?"Too many requests. Try again shortly.":"Could not connect or save. Try again.");
        visible.more=false;visible.count=0;controls();return;
    }
    if(visible.op==ADD){added=true;current=(job_t){.op=MINE};enqueue(current);return;}
    lv_label_set_text(status,added?"Coffee added to your collection":current.op==MINE?"My coffee collection":"Search results - tap Add");added=false;
    draw_results();controls();
}
static void go_home(lv_event_t *e){(void)e;if(!busy){added=false;lv_obj_clean(list);memset(&visible,0,sizeof(visible));lv_screen_load(home_screen);}}
static void mine(lv_event_t *e){(void)e;if(busy)return;current=(job_t){.op=MINE};lv_obj_clean(list);enqueue(current);}
static void open_collection(lv_event_t *e){(void)e;lv_screen_load(collection);mine(NULL);}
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
    back_btn=button(collection,20,36,136,54,"Back",go_home,NULL);
    text(collection,174,42,420,48,&icb_title_36,"Your coffees");
    mine_btn=button(collection,20,100,220,54,"My coffees",mine,NULL);
    search_btn=button(collection,254,100,240,54,"Search ICB",keyboard,NULL);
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
    button(home,24,302,356,64,"Add coffees",open_collection,NULL);
    jobs=xQueueCreate(1,sizeof(job_t));results=xQueueCreate(1,sizeof(result_t));
    ready=jobs&&results&&xTaskCreate(worker,"coffee_collection",8192,NULL,3,NULL)==pdPASS;
    lv_timer_create(tick,200,NULL);
}

#else
#include "coffee_collection.h"
void coffee_collection_build(lv_obj_t *home) { (void)home; }
#endif
