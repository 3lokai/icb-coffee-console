#include "bag_picker.h"
#include "bags.h"
#include "assets.h"
#include "brand.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define API "https://api.indiancoffeebeans.com/v1/console/bags?limit=" "12"
#define CACHE_PATH ASSET_DIR "/bags.json"
#define BODY_MAX 8192
typedef enum { FRESH, STALE, NONE, NOT_LINKED } state_t;
typedef struct { state_t state; bag_list_t list; } result_t;
static QueueHandle_t jobs, results;
static lv_obj_t *screen, *list, *status;
static lv_obj_t *back_screen;
static void (*changed_cb)(void);
static result_t visible;
static bool busy, ready;
static char sel_id[37], sel_name[121];
static char *body; // worker only
static size_t used;
static bool overflow;
static char etag_in[81];

static bool token_read(char out[65])
{
    nvs_handle_t n;
    if(nvs_open("icb_account",NVS_READONLY,&n)!=ESP_OK)return false;
    size_t len=65;esp_err_t e=nvs_get_str(n,"token",out,&len);nvs_close(n);
    return e==ESP_OK&&strlen(out)==64&&strspn(out,"0123456789abcdef")==64;
}
static esp_err_t receive(esp_http_client_event_t *e)
{
    if(e->event_id==HTTP_EVENT_ON_HEADER&&!strcasecmp(e->header_key,"ETag")){snprintf(etag_in,sizeof(etag_in),"%s",e->header_value);return ESP_OK;}
    if(e->event_id==HTTP_EVENT_ON_DATA&&e->data_len>0){
        if((size_t)e->data_len>=BODY_MAX-used){overflow=true;return ESP_FAIL;}
        memcpy(body+used,e->data,e->data_len);used+=e->data_len;body[used]=0;
    }
    return ESP_OK;
}
void bag_picker_wipe(void){remove(CACHE_PATH);}
static bool cache_read(const char fp[9],bag_list_t *l,char etag[81])
{
    FILE *f=fopen(CACHE_PATH,"r");if(!f)return false;
    size_t n=fread(body,1,BODY_MAX-1,f);bool whole=feof(f);fclose(f);body[n]=0;
    return whole&&bags_cache_load(body,fp,l,etag);
}
static void cache_write(const char fp[9],const bag_list_t *l,const char *etag)
{
    size_t n=bags_cache_dump(l,fp,etag,body,BODY_MAX);if(!n)return;
    const char *part=CACHE_PATH ".part";
    FILE *f=fopen(part,"w");if(!f)return;
    bool ok=fwrite(body,1,n,f)==n;ok=fclose(f)==0&&ok;
    if(ok)ok=rename(part,CACHE_PATH)==0;
    if(!ok)remove(part);
}
static void run_job(result_t *r)
{
    memset(r,0,sizeof(*r));r->state=NONE;
    char token[65]={0};
    if(!token_read(token)){bag_picker_wipe();r->state=NOT_LINKED;return;}
    char fp[9],auth[80],etag[81]="";bag_list_t *cached=heap_caps_malloc(sizeof(bag_list_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!cached){memset(token,0,sizeof(token));return;}
    bags_fingerprint(token,fp);
    bool have=cache_read(fp,cached,etag);
    esp_http_client_config_t cfg={.url=API,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=8000,.disable_auto_redirect=true,.event_handler=receive,.method=HTTP_METHOD_GET,.buffer_size=1024};
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    int http=-1;
    if(c){
        snprintf(auth,sizeof(auth),"Bearer %s",token);esp_http_client_set_header(c,"Authorization",auth);
        if(have&&etag[0])esp_http_client_set_header(c,"If-None-Match",etag);
        used=0;overflow=false;body[0]=0;etag_in[0]=0;
        http=esp_http_client_perform(c)==ESP_OK&&!overflow?esp_http_client_get_status_code(c):-1;
        esp_http_client_cleanup(c);memset(auth,0,sizeof(auth));
    }
    memset(token,0,sizeof(token));
    switch(bags_interpret(http,body,&r->list)){
    case BAGS_OK:r->state=FRESH;cache_write(fp,&r->list,etag_in);break;
    case BAGS_NOT_MODIFIED:if(have){r->list=*cached;r->state=FRESH;break;}// 304 without our cache: treat as failure
        // fallthrough
    case BAGS_ERROR:if(have){r->list=*cached;r->state=STALE;}break;
    case BAGS_NOT_LINKED:bag_picker_wipe();r->state=NOT_LINKED;break;
    }
    memset(body,0,used);free(cached);
}
static void worker(void *arg)
{
    (void)arg;
    int j;static result_t r;
    while(xQueueReceive(jobs,&j,portMAX_DELAY)==pdTRUE){run_job(&r);xQueueOverwrite(results,&r);}
}
const char *bag_picker_id(void){return sel_id;}
const char *bag_picker_label(void){return sel_id[0]?sel_name:"No bag";}
void bag_picker_clear(void){sel_id[0]=sel_name[0]=0;}
static void leave(void){if(changed_cb)changed_cb();lv_screen_load(back_screen);}
static void picked(lv_event_t *e)
{
    int i=(int)(intptr_t)lv_event_get_user_data(e);
    if(i==0)bag_picker_clear();
    else if(i<=visible.list.count){const bag_t *b=&visible.list.items[i-1];snprintf(sel_id,sizeof(sel_id),"%s",b->id);snprintf(sel_name,sizeof(sel_name),"%s",b->name);}
    else return;
    leave();
}
static void back_clicked(lv_event_t *e){(void)e;leave();}
static lv_obj_t *label(lv_obj_t *p,int x,int y,int w,int h,const lv_font_t *font,const char *s)
{
    lv_obj_t *l=lv_label_create(p);lv_obj_set_pos(l,x,y);lv_obj_set_size(l,w,h);
    lv_obj_set_style_text_font(l,font,0);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_label_set_text(l,s);return l;
}
static void row(int i,const char *title,const char *sub)
{
    lv_obj_t *r=lv_obj_create(list);lv_obj_remove_style_all(r);lv_obj_set_size(r,736,76);
    lv_obj_set_style_bg_color(r,lv_color_hex(C_SURFACE),0);lv_obj_set_style_bg_opa(r,LV_OPA_COVER,0);
    lv_obj_set_style_radius(r,10,0);lv_obj_remove_flag(r,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(r,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r,picked,LV_EVENT_CLICKED,(void *)(intptr_t)i);
    label(r,12,8,712,32,&icb_ui_28,title);label(r,12,43,712,28,&icb_small_20,sub);
}
static void draw(void)
{
    lv_obj_clean(list);
    row(0,"No bag / generic coffee","Brew without choosing a bag");
    for(int i=0;i<visible.list.count;++i){
        const bag_t *b=&visible.list.items[i];char sub[260],w[24]="",d[40]="";
        if(b->remaining_g>=0)snprintf(w,sizeof(w),"  %d g left",b->remaining_g);
        if(b->roast_date[0])snprintf(d,sizeof(d),"  roasted %s",b->roast_date);
        snprintf(sub,sizeof(sub),"%s%s%s",b->roaster,d,w);
        row(i+1,b->name,sub);
    }
}
static void tick(lv_timer_t *t)
{
    (void)t;
    if(!results||xQueueReceive(results,&visible,0)!=pdTRUE)return;
    busy=false;
    if(visible.state==FRESH&&sel_id[0]){ // selection no longer on the shelf: drop it, never reroute
        bool found=false;for(int i=0;i<visible.list.count;++i)found|=!strcmp(visible.list.items[i].id,sel_id);
        if(!found){bag_picker_clear();if(changed_cb)changed_cb();}
    }
    lv_label_set_text(status,visible.state==FRESH?"Your bags":visible.state==STALE?"Saved list (offline), may be out of date":
        visible.state==NOT_LINKED?"Link your ICB account in Settings to see your bags":"Could not load your bags");
    if(visible.state==FRESH&&visible.list.more)lv_label_set_text(status,"Your most recent bags. Manage the rest in the ICB app");
    draw();
}
void bag_picker_open(lv_obj_t *back,void (*changed)(void))
{
    back_screen=back;changed_cb=changed;
    memset(&visible,0,sizeof(visible));draw();
    lv_label_set_text(status,"Loading bags...");
    int j=0;
    if(!busy&&ready&&xQueueSend(jobs,&j,0)==pdTRUE)busy=true;
    else lv_label_set_text(status,"Bag service unavailable");
    lv_screen_load(screen);
}
void bag_picker_build(void)
{
    screen=lv_obj_create(NULL);lv_obj_set_style_pad_all(screen,0,0);lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *b=lv_button_create(screen);brand_outline(b);lv_obj_set_pos(b,20,36);lv_obj_set_size(b,136,54);
    lv_obj_t *l=lv_label_create(b);lv_obj_set_style_text_font(l,&icb_small_20,0);lv_label_set_text(l,"Back");lv_obj_center(l);
    lv_obj_add_event_cb(b,back_clicked,LV_EVENT_CLICKED,NULL);
    label(screen,174,42,600,48,&icb_title_36,"Choose a bag");
    status=label(screen,24,100,752,28,&icb_small_20,"");
    list=lv_obj_create(screen);lv_obj_remove_style_all(list);lv_obj_set_pos(list,24,136);lv_obj_set_size(list,752,330);
    lv_obj_set_flex_flow(list,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(list,8,0);lv_obj_set_scroll_dir(list,LV_DIR_VER);
    body=heap_caps_malloc(BODY_MAX,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    jobs=xQueueCreate(1,sizeof(int));results=xQueueCreate(1,sizeof(result_t));
    ready=body&&jobs&&results&&xTaskCreate(worker,"bag_picker",8192,NULL,3,NULL)==pdPASS;
    lv_timer_create(tick,200,NULL);
}
