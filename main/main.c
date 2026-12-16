#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_ota_ops.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "sd_test.h"
#include "brewer_visuals.h"
#include "push.h"
#include "recipe_store.h"
#include "network_test.h"
#include "audio.h"
#include "brand.h"
#include "assets.h"
#include <dirent.h>
#include <strings.h>
#include <time.h>
#include "bag_picker.h"
#include "bag_usage.h"
#include "brew_ui.h"
#include "coffee_collection.h"
#include "brew_records.h"
#include "display_ui.h"
#include "connect_ui.h"
#include "icb_account.h"
#include "clock.h"
#include "scale.h"

static const char *TAG = "coffee_console";
static lv_obj_t *touch_status;
static unsigned touch_count;
static lv_obj_t *sd_status;
static lv_obj_t *sd_button;
static TaskHandle_t main_task;
static lv_obj_t *wifi_status;
static lv_obj_t *clock_status;
static lv_obj_t *ble_status;
#define TEST_SD BIT0

static void audio_clicked(lv_event_t *event)
{
    (void)event;
    audio_cue(CUE_TEST);
}

static void sd_clicked(lv_event_t *event)
{
    (void)event;
    lv_obj_add_state(sd_button, LV_STATE_DISABLED);
    lv_label_set_text(sd_status, "SD: testing...");
    xTaskNotify(main_task, TEST_SD, eSetBits);
}

static void touch_clicked(lv_event_t *event)
{
    (void)event;
    ++touch_count;
    lv_label_set_text_fmt(touch_status, "Touch: OK (%u taps)", touch_count);
    ESP_LOGI(TAG, "Touch button clicked: %u", touch_count);
}

static void go_to(lv_event_t *event)
{
    lv_screen_load(lv_event_get_user_data(event));
}

static lv_obj_t *screen_new(const char *title)
{
    lv_obj_t *screen = lv_obj_create(NULL); // the brand theme colours it
    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &icb_title_36, 0);
    lv_label_set_text(label, title);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 34); // below the battery indicator
    return screen;
}

static lv_obj_t *nav_button(lv_obj_t *parent, const char *text, lv_obj_t *target)
{
    lv_obj_t *button = lv_button_create(parent);
    brand_outline(button);
    lv_obj_set_size(button, 220, 64);
    lv_obj_add_event_cb(button, go_to, LV_EVENT_CLICKED, target);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

// Home: unstyled Sprint 1 prototype readout. ponytail: brew timer is manual;
// the Sprint 2 brew engine decides when brews start and stop.
static lv_obj_t *dashboard_screen, *quick_status, *hero_image, *hero_clock;
static lv_image_dsc_t *hero_asset;
static unsigned hero_index;
static void rotate_hero(lv_timer_t *t)
{
    (void)t;
    if(lv_screen_active()!=dashboard_screen)return;
    DIR *d=opendir(ASSET_DIR "/saver");if(!d)return;
    char names[16][40];unsigned n=0;struct dirent *e;
    while(n<16&&(e=readdir(d))){size_t len=strlen(e->d_name);if(len>4&&len<40&&!strcasecmp(e->d_name+len-4,".bin"))strcpy(names[n++],e->d_name);}
    closedir(d);if(!n)return;
    char path[100];snprintf(path,sizeof(path),ASSET_DIR "/saver/%s",names[hero_index++%n]);
    lv_image_dsc_t *image=asset_image_load(path);if(!image)return;
    lv_image_set_src(hero_image,image);asset_image_free(hero_asset);hero_asset=image;
}
static lv_obj_t *boot_screen,*boot_picture;
static lv_image_dsc_t *boot_asset;
static unsigned boot_frame;
static lv_timer_t *boot_frames;
static void boot_frame_tick(lv_timer_t *t)
{
    (void)t;
    char path[96];snprintf(path,sizeof(path),ASSET_DIR "/boot/%03u.bin",boot_frame++);
    lv_image_dsc_t *image=asset_image_load(path);
    if(!image){lv_timer_pause(boot_frames);return;}
    lv_image_set_src(boot_picture,image);asset_image_free(boot_asset);boot_asset=image;
}
static void boot_finished(lv_timer_t *t)
{
    if(boot_frames){lv_timer_delete(boot_frames);boot_frames=NULL;}
    lv_screen_load(dashboard_screen);rotate_hero(NULL);lv_obj_delete(boot_screen);boot_screen=NULL;asset_image_free(boot_asset);boot_asset=NULL;lv_timer_delete(t);
}
static void boot_fade(void *obj,int32_t v){lv_obj_set_style_opa(obj,(lv_opa_t)v,0);}
static void show_boot(void)
{
    lv_obj_t *boot=boot_screen=lv_obj_create(NULL);lv_obj_set_style_bg_color(boot,lv_color_hex(C_GROUND),0);
    boot_picture=lv_image_create(boot);lv_obj_set_size(boot_picture,800,480);lv_obj_center(boot_picture);lv_image_set_inner_align(boot_picture,LV_IMAGE_ALIGN_CONTAIN);
    boot_frames=lv_timer_create(boot_frame_tick,150,NULL);boot_frame_tick(NULL);
    lv_obj_t *mark=lv_label_create(boot);lv_obj_set_style_text_font(mark,&icb_title_36,0);lv_label_set_text(mark,"Coffee Console");lv_obj_align(mark,LV_ALIGN_CENTER,0,-18);
    lv_obj_t *subtitle=lv_label_create(boot);lv_label_set_text(subtitle,"INDIAN COFFEE BEANS");lv_obj_align(subtitle,LV_ALIGN_CENTER,0,38);
    lv_anim_t anim;lv_anim_init(&anim);lv_anim_set_var(&anim,mark);lv_anim_set_exec_cb(&anim,boot_fade);lv_anim_set_values(&anim,0,255);lv_anim_set_duration(&anim,1000);lv_anim_start(&anim);
    lv_screen_load(boot);lv_timer_create(boot_finished,2400,NULL);
}
// Retained ABI for screen-idle and OTA guards; no separate manual workflow.
bool manual_timer_busy(void) { return false; }

static void home_update(lv_timer_t *t)
{
    (void)t;
    if(lv_screen_active()!=dashboard_screen)return;
    scale_state_t s;scale_get(&s);
    const char *status=s.live?"Scale connected":"No scale - manual pours";
    if(strcmp(lv_label_get_text(quick_status),status))lv_label_set_text(quick_status,status);
    char clock[96],wifi[96];network_test_status(wifi,sizeof(wifi),clock,sizeof(clock));
    if(clock_valid()||strstr(clock," IST")){time_t now=time(NULL);struct tm tm;if(localtime_r(&now,&tm))strftime(clock,sizeof(clock),display_ui_clock_12h()?"%I:%M %p  |  %a, %d %b":"%H:%M  |  %a, %d %b",&tm);}
    else snprintf(clock,sizeof(clock),"Coffee Console");
    if(strcmp(lv_label_get_text(hero_clock),clock))lv_label_set_text(hero_clock,clock);
}

static esp_err_t sd_result = ESP_FAIL;

static void display_test(void)
{
    ESP_LOGI(TAG, "Starting official 4.3C BSP display and GT911");
    nvs_flash_init(); // early, for saved Settings; network_test_start() checks the result
    lv_display_t *display = bsp_display_start(); // upright only: the rotated adapter path garbles redraws
    if (display == NULL) {
        ESP_LOGE(TAG, "BSP display start failed");
        return;
    }
    clock_restore(); // the display start brought up I2C
    // Before the screens: they show pictures from the card. After the display: it sets up the
    // IO expander that powers the card.
    sd_result = sd_test_mount_inspect();
    recipes_load();
    brew_records_start();
    usage_store_start();
    brewer_visuals_load();
    ESP_ERROR_CHECK(bsp_display_lock(1000));
    brand_theme_apply(); // before any object: the theme styles objects as they're created
    // Home -> Settings -> Diagnostics. Diagnostics is the Sprint 0 hardware-test screen.
    lv_obj_t *home=lv_obj_create(NULL);lv_obj_set_style_pad_all(home,0,0);lv_obj_remove_flag(home,LV_OBJ_FLAG_SCROLLABLE);
    dashboard_screen=home;
    // The obsolete quick-scale workflow is no longer exposed. Keep legacy timer API for OTA.
    lv_obj_t *settings=screen_new("Settings");
    lv_obj_t *screen=screen_new("Diagnostics");
    // Full-bleed picture behind everything; a fade from the left keeps text and buttons readable.
    hero_image=lv_image_create(home);lv_obj_set_pos(hero_image,0,0);lv_obj_set_size(hero_image,800,480);
    lv_image_set_inner_align(hero_image,LV_IMAGE_ALIGN_COVER);
    lv_obj_t *scrim=lv_obj_create(home);lv_obj_remove_style_all(scrim);lv_obj_set_size(scrim,560,480);
    lv_obj_set_style_bg_opa(scrim,LV_OPA_COVER,0);lv_obj_set_style_bg_color(scrim,lv_color_hex(C_GROUND),0);
    lv_obj_set_style_bg_grad_color(scrim,lv_color_hex(C_GROUND),0);lv_obj_set_style_bg_grad_dir(scrim,LV_GRAD_DIR_HOR,0);
    lv_obj_set_style_bg_main_opa(scrim,LV_OPA_80,0);lv_obj_set_style_bg_grad_opa(scrim,LV_OPA_TRANSP,0);
    lv_obj_set_style_bg_main_stop(scrim,96,0);lv_obj_remove_flag(scrim,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *welcome=lv_label_create(home);lv_obj_set_style_text_font(welcome,&icb_title_36,0);
    lv_obj_set_pos(welcome,24,88);lv_obj_set_width(welcome,356);lv_label_set_text(welcome,"Time for coffee.");
    lv_obj_t *sub=lv_label_create(home);lv_obj_set_style_text_font(sub,&icb_ui_28,0);
    lv_obj_set_pos(sub,24,142);lv_obj_set_width(sub,400);lv_label_set_text(sub,"A moment to slow down."); // 362 px wide: 356 wrapped onto the status line
    hero_clock=lv_label_create(home);lv_obj_set_pos(hero_clock,24,48);lv_obj_set_size(hero_clock,356,40);lv_label_set_long_mode(hero_clock,LV_LABEL_LONG_DOT);
    quick_status=lv_label_create(home);lv_obj_set_pos(quick_status,24,184);lv_obj_set_size(quick_status,356,40);
    lv_obj_set_style_text_color(quick_status,lv_color_hex(C_ACCENT),0);lv_label_set_text(quick_status,"Searching for scale...");
    lv_obj_t *settings_button=nav_button(home,"Settings",settings);lv_obj_set_size(settings_button,356,64);lv_obj_set_pos(settings_button,24,380);
    lv_obj_t *back = nav_button(settings, "Back", home);
    lv_obj_set_width(back, 150);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_t *diagnostics = nav_button(settings, "Diagnostics", screen);
    lv_obj_set_width(diagnostics, 360);
    lv_obj_align(diagnostics, LV_ALIGN_TOP_MID, 190, 404); // 2 x 2 with Display, My brewers, Connections
    back = nav_button(screen, "Back", settings);
    lv_obj_set_width(back, 150);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_timer_create(home_update,1000,NULL);
    lv_timer_create(rotate_hero,12000,NULL);
    brew_ui_build(home);
    coffee_collection_build(home);
    bag_picker_build();
    display_ui_build(settings, home);
    brew_ui_build_settings(settings);
    connect_ui_build(settings);
    display_ui_load_settings(); // NVS is up (above); sets the backlight
    brewer_owned_load();
    lv_obj_t *label;
    lv_obj_t *status = lv_label_create(screen);
    lv_label_set_text(status, "Display: OK");
    lv_obj_align(status, LV_ALIGN_TOP_MID, 0, 90);
    touch_status = lv_label_create(screen);
    lv_label_set_text(touch_status, "Touch: waiting for tap");
    lv_obj_align(touch_status, LV_ALIGN_TOP_MID, 0, 122);
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_style_text_font(button, &icb_small_20, 0);
    lv_obj_set_size(button, 300, 64);
    lv_obj_align(button, LV_ALIGN_TOP_MID, 0, 152);
    lv_obj_add_event_cb(button, touch_clicked, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, "Tap to test touch");
    lv_obj_center(label);
    sd_status = lv_label_create(screen);
    lv_label_set_text(sd_status, "SD: inspecting...");
    lv_obj_align(sd_status, LV_ALIGN_TOP_MID, 0, 228);
    sd_button = lv_button_create(screen);
    lv_obj_set_style_text_font(sd_button, &icb_small_20, 0);
    lv_obj_set_size(sd_button, 300, 56);
    lv_obj_align(sd_button, LV_ALIGN_TOP_MID, 0, 258);
    lv_obj_add_state(sd_button, LV_STATE_DISABLED);
    lv_obj_add_event_cb(sd_button, sd_clicked, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(sd_button);
    lv_label_set_text(label, "Run SD write/read test");
    lv_obj_center(label);
    wifi_status = lv_label_create(screen);
    lv_label_set_text(wifi_status, "Wi-Fi: pending");
    lv_obj_align(wifi_status, LV_ALIGN_TOP_MID, 0, 330);
    clock_status = lv_label_create(screen);
    lv_label_set_text(clock_status, "Time: waiting for NTP");
    lv_obj_align(clock_status, LV_ALIGN_TOP_MID, 0, 360);
    lv_obj_t *audio_button = lv_button_create(screen);
    brand_outline(audio_button);
    lv_obj_set_style_text_font(audio_button, &icb_small_20, 0);
    lv_obj_set_size(audio_button, 220, 56);
    lv_obj_align(audio_button, LV_ALIGN_TOP_LEFT, 20, 408);
    lv_obj_add_event_cb(audio_button, audio_clicked, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(audio_button);
    lv_label_set_text(label, "Beep (cue volume)");
    lv_obj_center(label);
    lv_obj_t *firmware = lv_label_create(screen); // which build a Wi-Fi update left running
    lv_obj_set_style_text_font(firmware, &icb_small_20, 0);
    lv_obj_set_style_text_color(firmware, lv_color_hex(C_MUTED), 0);
    lv_label_set_text_fmt(firmware, "Firmware %s (%s)", esp_app_get_description()->version,
                          esp_ota_get_running_partition()->label);
    lv_obj_align(firmware, LV_ALIGN_TOP_RIGHT, -16, 395);
    ble_status = lv_label_create(screen);
    lv_label_set_text(ble_status, "BLE: starting");
    lv_obj_align(ble_status, LV_ALIGN_TOP_RIGHT, -16, 425);
    show_boot();
    bsp_display_unlock();
    ESP_LOGI(TAG, "Display test ready; confirm screen and tap button");
}

void app_main(void)
{
    main_task = xTaskGetCurrentTaskHandle();
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_bytes = 0;
    ESP_ERROR_CHECK(esp_flash_get_size(NULL, &flash_bytes));
    size_t psram_bytes = esp_psram_get_size();

    ESP_LOGI(TAG, "Coffee Console: serial bring-up; ESP-IDF %s", esp_get_idf_version());
    ESP_LOGI(TAG, "ESP32-S3 revision %u, %u cores", chip.revision, chip.cores);
    ESP_LOGI(TAG, "Detected flash: %" PRIu32 " bytes; PSRAM: %zu bytes",
             flash_bytes, psram_bytes);
    if (flash_bytes != 16 * 1024 * 1024 || psram_bytes != 8 * 1024 * 1024) {
        ESP_LOGE(TAG, "Memory size differs from expected 16 MB flash / 8 MB PSRAM");
    }
    display_test();
    // After the display: both set up pins on the shared IO expander (backlight, amp).
    esp_err_t audio_result = audio_start();
    ESP_LOGI(TAG, "Audio startup: %s", esp_err_to_name(audio_result));
    if (sd_status != NULL) {
        ESP_ERROR_CHECK(bsp_display_lock(1000));
        lv_label_set_text(sd_status, sd_result == ESP_OK ? "SD: mounted; inspection OK" : "SD: mount/inspection failed");
        if (sd_result == ESP_OK) lv_obj_remove_state(sd_button, LV_STATE_DISABLED);
        bsp_display_unlock();
    }
    esp_err_t network_result = network_test_start();
    ESP_LOGI(TAG, "Network startup: %s", esp_err_to_name(network_result));
    icb_account_start();
    push_start(); // Wi-Fi updates and file uploads (docs/ota.md)
    esp_err_t ble_result = scale_start(); // After NVS init in network_test_start().
    ESP_LOGI(TAG, "BLE startup: %s", esp_err_to_name(ble_result));

    int battery_mv = 0;
    for (unsigned loop = 0;; ++loop) {
        if (loop % 6 == 0) { // every 30 s; the BSP read averages 10 samples over ~2 s
            uint16_t mv;
            if (bsp_get_custom_io_adc(&mv) == ESP_OK) {
                battery_mv = battery_mv ? (battery_mv * 3 + mv) / 4 : mv; // smooth load-driven dips
                display_ui_set_battery(battery_mv);
                ESP_LOGI(TAG, "Battery: %u mV raw, %d mV smoothed", mv, battery_mv);
                // Discharge log for calibrating main/battery.c: works with no Wi-Fi, and the
                // last line before the board dies marks 0 %. Open/close each time so a power
                // cut loses at most one line. No card: skipped.
                FILE *log = fopen(ASSET_DIR "/battery.csv", "a");
                if (log) {
                    if (loop == 0) fputs("# boot\nuptime_s,raw_mv,smoothed_mv\n", log);
                    fprintf(log, "%" PRId64 ",%u,%d\n", esp_timer_get_time() / 1000000, mv, battery_mv);
                    fclose(log);
                }
            }
        }
        if (loop == 2) push_confirm_boot(); // ran 10 s: keep this firmware (else it rolls back)
        char wifi[96], clock[64], ble[64];
        network_test_status(wifi, sizeof(wifi), clock, sizeof(clock));
        scale_status(ble, sizeof(ble));
        if (wifi_status != NULL && bsp_display_lock(100) == ESP_OK) { // Busy display: skip this refresh.
            lv_label_set_text(wifi_status, wifi);
            lv_label_set_text(clock_status, clock);
            lv_label_set_text(ble_status, ble);
            bsp_display_unlock();
        }
        ESP_LOGI(TAG, "Alive: %" PRId64 " s; free heap: %" PRIu32 " bytes",
                 esp_timer_get_time() / 1000000, esp_get_free_heap_size());
        uint32_t tests = 0;
        xTaskNotifyWait(0, UINT32_MAX, &tests, pdMS_TO_TICKS(5000));
        if (tests & TEST_SD) {
            sd_result = sd_test_write_read_delete();
            ESP_ERROR_CHECK(bsp_display_lock(0)); // 0 = wait as long as it takes
            lv_label_set_text(sd_status, sd_result == ESP_OK ? "SD: write/read/delete OK" : "SD: test FAILED (see log)");
            lv_obj_remove_state(sd_button, LV_STATE_DISABLED);
            bsp_display_unlock();
        }
    }
}
