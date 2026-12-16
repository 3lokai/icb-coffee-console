#include "icb_account.h"
#include "bag_picker.h"
#include "bag_usage.h"
#include "brand.h"
#include "brew_ui.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs.h"
#include "cJSON.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "esp_netif.h"

#define SITE "https://www.indiancoffeebeans.com"
#define API "https://api.indiancoffeebeans.com/v1/console"
#define START_URL API "/device/start"
#define SESSION_URL API "/device/session"
#define TOKEN_LEN 65
#define CODE_LEN 33
typedef enum { INIT, SIGNED_OUT, STARTING, WAITING, LINKED, OFFLINE, ERROR_STATE, UNLINKING } account_state_t;
typedef enum { CMD_PAIR, CMD_UNLINK, CMD_CHECK } command_t;
typedef struct {
    account_state_t state;
    char code[CODE_LEN];
    char message[112];
    int64_t expires_ms;
} view_t;
static QueueHandle_t commands;
static portMUX_TYPE view_lock = portMUX_INITIALIZER_UNLOCKED;
static view_t view;
static lv_obj_t *account, *status_label, *hint, *pair_btn, *unlink_btn, *qr, *code_label, *check_btn, *back_target;
static char token[TOKEN_LEN]; // worker-owned; never on SD or serial
static char rendered_code[CODE_LEN];
static bool worker_ready;

static int64_t now_ms(void) { return esp_timer_get_time()/1000; }
static void publish(account_state_t state,const char *message,const char *code,int64_t expires)
{
    view_t next={.state=state,.expires_ms=expires};
    snprintf(next.message,sizeof(next.message),"%s",message?message:"");
    if(code)snprintf(next.code,sizeof(next.code),"%s",code);
    portENTER_CRITICAL(&view_lock);
    view=next;
    portEXIT_CRITICAL(&view_lock);
}
static view_t snapshot(void)
{
    portENTER_CRITICAL(&view_lock);
    view_t copy=view;
    portEXIT_CRITICAL(&view_lock);
    return copy;
}
static bool valid_hex(const char *s,size_t n)
{
    return s&&strlen(s)==n&&strspn(s,"0123456789abcdef")==n;
}
static void random_hex(char *out)
{
    uint8_t b[32];
    esp_fill_random(b,sizeof(b));
    const char *hex="0123456789abcdef";
    for(unsigned i=0;i<sizeof(b);++i){out[2*i]=hex[b[i]>>4];out[2*i+1]=hex[b[i]&15];}
    out[64]=0;
}
static bool persist_token(const char *value)
{
    nvs_handle_t n;
    if(nvs_open("icb_account",NVS_READWRITE,&n)!=ESP_OK)return false;
    esp_err_t err=*value?nvs_set_str(n,"token",value):nvs_erase_key(n,"token");
    if(err==ESP_ERR_NVS_NOT_FOUND&&!*value)err=ESP_OK;
    if(err==ESP_OK)err=nvs_commit(n);
    nvs_close(n);
    return err==ESP_OK;
}
static void load_token(void)
{
    nvs_handle_t n;
    if(nvs_open("icb_account",NVS_READONLY,&n)!=ESP_OK)return;
    size_t len=sizeof(token);
    if(nvs_get_str(n,"token",token,&len)!=ESP_OK||!valid_hex(token,64))memset(token,0,sizeof(token));
    nvs_close(n);
}
typedef struct { char data[1024]; size_t used; bool overflow; } response_t;
static esp_err_t receive(esp_http_client_event_t *e)
{
    response_t *r=e->user_data;
    if(e->event_id==HTTP_EVENT_ON_DATA&&e->data_len>0){
        if((size_t)e->data_len>=sizeof(r->data)-r->used){r->overflow=true;return ESP_FAIL;}
        memcpy(r->data+r->used,e->data,e->data_len);
        r->used+=e->data_len;r->data[r->used]=0;
    }
    return ESP_OK;
}
static int request(const char *url,esp_http_client_method_t method,const char *body,bool auth,response_t *r)
{
    memset(r,0,sizeof(*r));
    esp_http_client_config_t cfg={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=8000,
        .disable_auto_redirect=true,.event_handler=receive,.user_data=r,.method=method,.buffer_size=1024};
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c)return -1;
    char bearer[80]={0};
    if(auth){snprintf(bearer,sizeof(bearer),"Bearer %s",token);esp_http_client_set_header(c,"Authorization",bearer);}
    if(body){esp_http_client_set_header(c,"Content-Type","application/json");esp_http_client_set_post_field(c,body,strlen(body));}
    esp_err_t err=esp_http_client_perform(c);
    int status=err==ESP_OK&&!r->overflow?esp_http_client_get_status_code(c):-1;
    // Never log the body or Authorization header; status and heap only.
    if(status!=200)ESP_LOGW("icb_account","%s %s -> %d, internal free %u",method==HTTP_METHOD_POST?"POST":method==HTTP_METHOD_DELETE?"DELETE":"GET",
        strrchr(url,'/'),err==ESP_OK?status:-1,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    if(err!=ESP_OK)ESP_LOGW("icb_account","transport: %s",esp_err_to_name(err));
    esp_http_client_cleanup(c);
    memset(bearer,0,sizeof(bearer));
    return status;
}
static void clear_local(void)
{
    if(!persist_token("")){
        publish(ERROR_STATE,"Could not erase saved login. Retry sign out.",NULL,0);
        return;
    }
    memset(token,0,sizeof(token));
    bag_picker_wipe();
    publish(SIGNED_OUT,"Not linked to ICB",NULL,0);
}
static void check_session(bool pairing)
{
    view_t old=snapshot();
    response_t r;
    int http=request(SESSION_URL,HTTP_METHOD_GET,NULL,true,&r);
    if(http!=200){
        if(pairing)publish(WAITING,"Waiting for connection / approval",old.code,old.expires_ms);
        else publish(OFFLINE,"Cannot verify ICB login. Try again.",NULL,0);
        return;
    }
    cJSON *root=cJSON_Parse(r.data);
    const cJSON *state=cJSON_GetObjectItemCaseSensitive(root,"state");
    const cJSON *uid=cJSON_GetObjectItemCaseSensitive(root,"user_id");
    const cJSON *name=cJSON_GetObjectItemCaseSensitive(root,"account");
    if(cJSON_IsString(state)&&!strcmp(state->valuestring,"linked")&&cJSON_IsString(uid)&&strlen(uid->valuestring)==36){
        char msg[112];
        snprintf(msg,sizeof(msg),"Linked: %.80s",cJSON_IsString(name)?name->valuestring:"ICB member");
        for(char *p=msg;*p;++p)if((unsigned char)*p<32||(unsigned char)*p>126)*p='?';
        publish(LINKED,msg,NULL,0); // pending token was already persisted before start
    }else if(cJSON_IsString(state)&&!strcmp(state->valuestring,"unlinked")){
        clear_local();
    }else if(cJSON_IsString(state)&&!strcmp(state->valuestring,"pending")&&pairing){
        publish(WAITING,"Scan and approve on your phone",old.code,old.expires_ms);
    }else publish(OFFLINE,"Unexpected ICB response. Check again.",NULL,0);
    cJSON_Delete(root);
}
static bool have_ip(void)
{
    esp_netif_ip_info_t ip;
    esp_netif_t *n=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    return n&&esp_netif_get_ip_info(n,&ip)==ESP_OK&&ip.ip.addr;
}
static void begin_pair(void)
{
    if(token[0]){publish(ERROR_STATE,"Sign out of the previous session first.",NULL,0);return;}
    if(!have_ip()){publish(SIGNED_OUT,"Connect to Wi-Fi first, then try again.",NULL,0);return;}
    publish(STARTING,"Connecting to ICB...",NULL,0);
    random_hex(token);
    // Save the pending token before sending, so a reboot after browser approval can recover.
    if(!persist_token(token)){
        memset(token,0,sizeof(token));publish(ERROR_STATE,"Could not save pairing. Check device storage.",NULL,0);return;
    }
    char body[96];
    snprintf(body,sizeof(body),"{\"token\":\"%s\"}",token);
    response_t r;
    int http=request(START_URL,HTTP_METHOD_POST,body,false,&r);
    memset(body,0,sizeof(body));
    cJSON *root=http==200?cJSON_Parse(r.data):NULL;
    const cJSON *code=cJSON_GetObjectItemCaseSensitive(root,"code"), *ttl=cJSON_GetObjectItemCaseSensitive(root,"expires_in");
    if(cJSON_IsString(code)&&valid_hex(code->valuestring,32)&&cJSON_IsNumber(ttl)&&ttl->valueint>0&&ttl->valueint<=300){
        publish(WAITING,"Scan and approve on your phone",code->valuestring,now_ms()+ttl->valueint*1000LL);
    }else{
        // Do not erase an uncertain token: sign out explicitly or check it.
        publish(ERROR_STATE,"Could not reach ICB. Checking again within a minute.",NULL,0);
    }
    cJSON_Delete(root);
}
static void unlink_account(void)
{
    if(!token[0]){clear_local();return;}
    publish(UNLINKING,"Disconnecting from ICB...",NULL,0);
    response_t r;
    int http=request(SESSION_URL,HTTP_METHOD_DELETE,NULL,true,&r);
    // 401/404: server holds no such session (or no endpoint yet); keeping the token would block re-pairing.
    if(http==200||http==401||http==404)clear_local();
    else publish(OFFLINE,"Could not revoke online. Retry when connected.",NULL,0);
}
// One waiting dose at a time. Returns ms until the next try.
static int send_usage(void)
{
    bag_use_t u;
    if(!usage_store_next(&u))return 0;
    char body[256];response_t r;
    int http=bag_usage_body(&u,body,sizeof(body))?request(API "/brews",HTTP_METHOD_POST,body,true,&r):400;
    if(!bag_usage_settled(http))return 60000;
    usage_store_drop(u.event_id);
    return 0;
}
static void worker(void *arg)
{
    (void)arg;
    load_token();
    // Wi-Fi gets its address ~2 s after this starts; a check before that always fails. No
    // network within 20 s: check anyway, which shows offline and retries every minute.
    for(int i=0;i<40&&!have_ip();++i)vTaskDelay(pdMS_TO_TICKS(500));
    if(token[0])check_session(false);
    else publish(SIGNED_OUT,"Not linked to ICB",NULL,0);
    int64_t last_check=now_ms(),next_usage=0;
    for(;;){
        command_t cmd;
        if(xQueueReceive(commands,&cmd,pdMS_TO_TICKS(1000))==pdTRUE){
            if(cmd==CMD_PAIR)begin_pair();
            else if(cmd==CMD_UNLINK)unlink_account();
            else if(cmd==CMD_CHECK&&token[0])check_session(snapshot().state==WAITING);
            last_check=now_ms();
        }
        view_t v=snapshot();
        if(v.state==WAITING&&now_ms()>=v.expires_ms){
            // Pending token expires server-side; check in case approval just succeeded.
            check_session(false);
            if(snapshot().state==OFFLINE)publish(OFFLINE,"Pairing expired or offline. Check or sign out.",NULL,0);
        }else if(v.state==WAITING&&now_ms()-last_check>=5000){
            check_session(true);last_check=now_ms();
        }else if((v.state==LINKED||v.state==OFFLINE||v.state==ERROR_STATE)&&token[0]&&now_ms()-last_check>=60000){
            check_session(false);last_check=now_ms();
        }
        if(snapshot().state==LINKED&&!brew_ui_busy()&&now_ms()>=next_usage)next_usage=now_ms()+send_usage();
    }
}
static void send_command(lv_event_t *e)
{
    if(!commands||!worker_ready||brew_ui_busy())return;
    command_t c=(command_t)(intptr_t)lv_event_get_user_data(e);
    xQueueSend(commands,&c,0);
}
static void go_back(lv_event_t *e){(void)e;lv_screen_load(back_target);}
static void open_account(lv_event_t *e){(void)e;lv_screen_load(account);}
static lv_obj_t *button(lv_obj_t *p,const char *name,int w,int h,lv_event_cb_t cb,void *arg)
{
    lv_obj_t *b=lv_button_create(p);brand_outline(b);lv_obj_set_size(b,w,h);
    lv_obj_t *l=lv_label_create(b);lv_label_set_text(l,name);lv_obj_center(l);
    lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,arg);return b;
}
static void visible(lv_obj_t *o,bool yes){lv_obj_set_flag(o,LV_OBJ_FLAG_HIDDEN,!yes);}
static void refresh(lv_timer_t *t)
{
    (void)t;
    if(lv_screen_active()!=account)return;
    view_t v=snapshot();
    if(strcmp(lv_label_get_text(status_label),v.message))lv_label_set_text(status_label,v.message);
    bool waiting=v.state==WAITING&&v.code[0];
    bool busy=v.state==STARTING||v.state==UNLINKING||v.state==INIT;
    visible(pair_btn,v.state==SIGNED_OUT);
    visible(unlink_btn,!busy&&v.state!=SIGNED_OUT);
    visible(check_btn,!busy&&!waiting&&v.state!=SIGNED_OUT);
    visible(qr,waiting);visible(code_label,waiting);
    if(waiting){
        if(strcmp(rendered_code,v.code)){
            char url[128];snprintf(url,sizeof(url),SITE "/console/link?code=%s",v.code);
#if LV_USE_QRCODE
            if(lv_qrcode_update(qr,url,strlen(url))!=LV_RESULT_OK)visible(qr,false);
#endif
            snprintf(rendered_code,sizeof(rendered_code),"%s",v.code);
        }
        char suffix[7];for(int i=0;i<6;++i){char c=v.code[26+i];suffix[i]=c>='a'&&c<='f'?c-32:c;}suffix[6]=0;
        char code[96];snprintf(code,sizeof(code),"Code: %s  |  %lld s left",suffix,(long long)((v.expires_ms-now_ms()>0?v.expires_ms-now_ms():0)/1000));
        lv_label_set_text(code_label,code);
        lv_label_set_text(hint,"Scan QR. Sign in and confirm the code.");
    }else{
        rendered_code[0]=0;
        lv_label_set_text(hint,v.state==LINKED?"Device access expires after 30 days.":"Your ICB password stays on your phone.");
    }
}
void icb_account_build(lv_obj_t *connections)
{
    back_target=connections;
    account=lv_obj_create(NULL);lv_obj_remove_flag(account,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *back=button(account,"Back",150,64,go_back,NULL);lv_obj_align(back,LV_ALIGN_TOP_LEFT,16,16);
    lv_obj_t *title=lv_label_create(account);lv_obj_set_style_text_font(title,&icb_title_36,0);
    lv_label_set_text(title,"ICB account");lv_obj_align(title,LV_ALIGN_TOP_MID,0,30);
    status_label=lv_label_create(account);lv_obj_set_style_text_font(status_label,&icb_small_20,0);
    lv_obj_set_width(status_label,740);lv_obj_set_style_text_align(status_label,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(status_label,LV_ALIGN_TOP_MID,0,90);
#if LV_USE_QRCODE
    qr=lv_qrcode_create(account);lv_qrcode_set_size(qr,218);
    lv_obj_set_style_border_width(qr,8,0);
    lv_obj_set_style_border_color(qr,lv_color_white(),0);
#else
    qr=lv_label_create(account);lv_label_set_text(qr,"QR support disabled in build");
#endif
    lv_obj_align(qr,LV_ALIGN_TOP_MID,0,124);visible(qr,false);
    code_label=lv_label_create(account);lv_obj_align(code_label,LV_ALIGN_TOP_MID,0,350);visible(code_label,false);
    hint=lv_label_create(account);lv_obj_align(hint,LV_ALIGN_BOTTOM_MID,0,-72);
    pair_btn=button(account,"Link with ICB",280,64,send_command,(void *)(intptr_t)CMD_PAIR);
    lv_obj_align(pair_btn,LV_ALIGN_CENTER,0,0);
    unlink_btn=button(account,"Sign out",200,56,send_command,(void *)(intptr_t)CMD_UNLINK);
    lv_obj_align(unlink_btn,LV_ALIGN_BOTTOM_RIGHT,-20,-12);visible(unlink_btn,false);
    check_btn=button(account,"Check login",200,56,send_command,(void *)(intptr_t)CMD_CHECK);
    lv_obj_align(check_btn,LV_ALIGN_BOTTOM_LEFT,20,-12);visible(check_btn,false);
    lv_obj_t *open=button(connections,"ICB account",220,64,open_account,NULL);
    lv_obj_align(open,LV_ALIGN_BOTTOM_RIGHT,-24,-12);
    lv_timer_create(refresh,500,NULL);
    publish(INIT,"Starting ICB account...",NULL,0);
}
void icb_account_start(void)
{
    commands=xQueueCreate(2,sizeof(command_t));
    if(commands&&xTaskCreate(worker,"icb_account",8192,NULL,3,NULL)==pdPASS)worker_ready=true;
    else publish(ERROR_STATE,"Account worker unavailable. Restart device.",NULL,0);
}
