#include "display_ui.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "assets.h"
#include "battery.h"
#include "audio.h"
extern bool manual_timer_busy(void);
#include "brand.h"
#include "brew_ui.h"
#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_wifi.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"
#include "scale.h"

// Mockups: docs/mockups/screensaver.png, docs/mockups/display-settings.png.
#define SAVER_BRIGHTNESS 25 // calibration knob: dimmed clock %
// Calibration knobs, smoothed mV on battery (2026-11-22 run, full load): 3400 left ~22 min,
// 3200 ~9 min, the board died at ~3000. A lighter load reads higher, so these fire a bit late.
#define BATTERY_WARN_MV 3400
#define BATTERY_EMPTY_MV 3200
#define ON_POWER_MV 4000
#define OPTIONS 5

static const char *TAG = "display";
static const uint8_t saver_min[OPTIONS] = {0, 1, 2, 5, 10}; // 0 = off
static const char *const saver_map[] = {"Off", "1 min", "2 min", "5 min", "10 min", ""};
static const uint8_t off_min[OPTIONS] = {5, 15, 30, 60, 0}; // 0 = never
static const char *const off_map[] = {"5 min", "15 min", "30 min", "1 h", "Never", ""};
static uint8_t saver_idx = 3, off_idx = 1; // 5 min, then 15 min
static uint8_t brightness = DISPLAY_BRIGHTNESS;
static lv_obj_t *bright_slider, *volume_slider, *hours_matrix;
static bool clock_12h;
bool display_ui_clock_12h(void) { return clock_12h; }
static const char *const hours_map[] = {"24-hour", "12-hour", ""};

typedef enum { AWAKE, SAVER, DARK } state_t;
static state_t state;
static int64_t saver_since_ms;
static lv_obj_t *saver, *back_to, *panel, *settings_screen, *home_screen;
static lv_obj_t *backdrop;
static lv_image_dsc_t *backdrop_image;
static unsigned backdrop_next;
static lv_obj_t *clock_label, *date_label, *battery_line, *saver_matrix, *off_matrix;
static lv_obj_t *battery, *battery_body, *battery_fill, *battery_nub, *battery_pct;
static volatile int battery_mv; // 0 = no reading yet

static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static lv_obj_t *plain(lv_obj_t *parent, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, w, h);
    return o;
}

static lv_obj_t *new_screen(void)
{
    lv_obj_t *s = lv_obj_create(NULL); // the brand theme colours it
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}

// ---- Settings, kept in NVS ----

static void save_settings(void);

void display_ui_load_settings(void)
{
    nvs_handle_t nvs;
    if (nvs_open("display", NVS_READONLY, &nvs) == ESP_OK) { // else nothing saved yet: defaults
        uint8_t v;
        if (nvs_get_u8(nvs, "saver", &v) == ESP_OK && v < OPTIONS) saver_idx = v;
        if (nvs_get_u8(nvs, "off", &v) == ESP_OK && v < OPTIONS) off_idx = v;
        if (nvs_get_u8(nvs, "bright", &v) == ESP_OK && v >= 10 && v <= 100) brightness = v;
        if (nvs_get_u8(nvs, "volume", &v) == ESP_OK && v <= 100) audio_set_volume(v);
        if (nvs_get_u8(nvs, "h12", &v) == ESP_OK) clock_12h = v == 1;
        nvs_close(nvs);
    }
    bsp_display_brightness_set(brightness);
    lv_slider_set_value(bright_slider, brightness, LV_ANIM_OFF);
    lv_slider_set_value(volume_slider, audio_volume(), LV_ANIM_OFF);
    lv_buttonmatrix_set_button_ctrl(saver_matrix, saver_idx, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_button_ctrl(off_matrix, off_idx, LV_BUTTONMATRIX_CTRL_CHECKED);
    if (hours_matrix) lv_buttonmatrix_set_button_ctrl(hours_matrix, clock_12h, LV_BUTTONMATRIX_CTRL_CHECKED);
}

static void save_settings(void)
{
    nvs_handle_t nvs;
    if (nvs_open("display", NVS_READWRITE, &nvs) != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed; settings not saved");
        return;
    }
    if (nvs_set_u8(nvs, "saver", saver_idx) != ESP_OK || nvs_set_u8(nvs, "off", off_idx) != ESP_OK ||
        nvs_set_u8(nvs, "bright", brightness) != ESP_OK ||
        nvs_set_u8(nvs, "volume", audio_volume()) != ESP_OK ||
        nvs_set_u8(nvs, "h12", clock_12h) != ESP_OK ||
        nvs_commit(nvs) != ESP_OK)
        ESP_LOGE(TAG, "NVS write failed; settings not saved");
    nvs_close(nvs);
}

static void option_changed(lv_event_t *e)
{
    lv_obj_t *m = lv_event_get_target(e);
    uint32_t i = lv_buttonmatrix_get_selected_button(m);
    if (m == hours_matrix) {
        if (i > 1) return;
        clock_12h = i == 1;
        save_settings();
        return;
    }
    if (i >= OPTIONS) return;
    if (m == saver_matrix) saver_idx = i;
    else off_idx = i;
    ESP_LOGI(TAG, "Screensaver after %s, then off after %s", saver_map[saver_idx], off_map[off_idx]);
    save_settings();
}

// ---- Battery indicator: one copy on the top layer, over every screen ----

void display_ui_set_battery(int mv)
{
    battery_mv = mv;
}

int display_ui_battery_mv(void)
{
    return battery_mv;
}

static void update_battery(void)
{
    static int shown_mv = -1;
    static lv_obj_t *shown_on;
    int mv = battery_mv;
    lv_obj_t *s = lv_screen_active();
    if (s != shown_on) { // the saver and the Display panel show it top right, like the mockups
        shown_on = s;
        if (s == saver || s == panel) lv_obj_align(battery, LV_ALIGN_TOP_RIGHT, -24, 24);
        else lv_obj_align(battery, LV_ALIGN_TOP_MID, 0, 4);
    }
    if (mv == shown_mv) return;
    shown_mv = mv;
    lv_obj_set_flag(battery, LV_OBJ_FLAG_HIDDEN, mv == 0);
    if (!mv) return;
    // shortcut: >= 4000 mV can only be the charger (a full cell on battery read <= 3960 under
    // load), so a flat cell on USB still shows a %; wire CHRG to an input to know for sure.
    bool on_power = mv >= ON_POWER_MV;
    int pct = on_power ? 100 : battery_percent(mv);
    lv_color_t c = lv_color_hex(mv < BATTERY_WARN_MV ? C_ACCENT : C_MUTED);
    lv_obj_set_style_border_color(battery_body, c, 0);
    lv_obj_set_style_bg_color(battery_fill, c, 0);
    lv_obj_set_style_bg_color(battery_nub, c, 0);
    lv_obj_set_style_text_color(battery_pct, c, 0);
    lv_obj_set_width(battery_fill, 22 * pct / 100);
    char buf[48];
    if (on_power) snprintf(buf, sizeof(buf), "On power");
    else snprintf(buf, sizeof(buf), "~%d%%", pct);
    set_text(battery_pct, buf);
    if (on_power) snprintf(buf, sizeof(buf), "On power - %d.%02d V", mv / 1000, mv % 1000 / 10);
    else snprintf(buf, sizeof(buf), "Battery %d.%02d V - est. %d%%", mv / 1000, mv % 1000 / 10, pct);
    set_text(battery_line, buf);
}

static void build_battery(void)
{
    battery = plain(lv_layer_top(), LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(battery, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(battery, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(battery, 8, 0);
    lv_obj_t *icon = plain(battery, 33, 16);
    battery_body = plain(icon, 30, 16); // 2 px outline, 2 px gap, 22 px of fill
    lv_obj_set_style_border_width(battery_body, 2, 0);
    lv_obj_set_style_radius(battery_body, 4, 0);
    lv_obj_set_style_pad_all(battery_body, 2, 0);
    battery_fill = plain(battery_body, 0, LV_PCT(100));
    lv_obj_set_style_bg_opa(battery_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(battery_fill, 1, 0);
    battery_nub = plain(icon, 3, 6);
    lv_obj_set_style_bg_opa(battery_nub, LV_OPA_COVER, 0);
    lv_obj_align(battery_nub, LV_ALIGN_RIGHT_MID, 0, 0);
    battery_pct = text(battery, &icb_small_20, C_MUTED);
    lv_obj_add_flag(battery, LV_OBJ_FLAG_HIDDEN); // until the first reading
}

// ---- Screensaver ----

static void update_clock(void)
{
    static const char *const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_year + 1900 < 2025) { // no NTP yet (the board's RTC isn't read)
        set_text(clock_label, "--:--");
        set_text(date_label, "Waiting for the time");
        return;
    }
    char buf[32];
    if (clock_12h) snprintf(buf, sizeof(buf), "%d:%02d", (t.tm_hour + 11) % 12 + 1, t.tm_min);
    else snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    set_text(clock_label, buf);
    snprintf(buf, sizeof(buf), "%s %d %s%s", days[t.tm_wday], t.tm_mday, months[t.tm_mon],
             !clock_12h ? "" : t.tm_hour < 12 ? ", AM" : ", PM");
    set_text(date_label, buf);
}

// Nothing on screen needs the scale or a quick network while the saver or dark screen is up.
static void set_idle(bool idle)
{
    scale_set_idle(idle);
    esp_wifi_set_ps(idle ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM); // stays connected; pushes slower
}

static void wake(lv_event_t *e)
{
    (void)e;
    if (state == AWAKE) return;
    set_idle(false);
    bsp_display_brightness_set(brightness);
    lv_screen_load(back_to);
    state = AWAKE;
    lv_display_trigger_activity(NULL);
    ESP_LOGI(TAG, "Awake");
}

// ---- Low battery ----

static lv_obj_t *battery_card;

static void close_card(lv_event_t *e)
{
    (void)e;
    lv_obj_delete(battery_card);
    battery_card = NULL;
}

// A card over every screen; with a button it can be dismissed.
static void show_card(const char *title, const char *body, bool dismissable)
{
    if (battery_card) lv_obj_delete(battery_card);
    battery_card = lv_obj_create(lv_layer_top());
    brand_card(battery_card);
    lv_obj_set_size(battery_card, 560, 300);
    lv_obj_center(battery_card);
    lv_obj_remove_flag(battery_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l = text(battery_card, &icb_title_36, C_ACCENT);
    lv_label_set_text(l, title);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 8);
    l = text(battery_card, &icb_small_20, C_INK);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, 500);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, body);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 70);
    if (!dismissable) return;
    lv_obj_t *b = lv_button_create(battery_card);
    lv_obj_set_size(b, 200, 64);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(b, close_card, LV_EVENT_CLICKED, NULL);
    l = lv_label_create(b);
    lv_label_set_text(l, "OK");
    lv_obj_center(l);
}

static void power_down(lv_timer_t *t)
{
    (void)t;
    ESP_LOGW(TAG, "Battery empty (%d mV): deep sleep until reset", battery_mv);
    bsp_display_brightness_set(0);
    esp_deep_sleep_start(); // no wake source: RESET, or battery switch off and on
}

// Warn once per discharge; at empty, sleep before the board browns out. Never mid-brew, and
// never with a brew still to be saved (that loses data; a brown-out later is no worse).
static void check_battery(void)
{
    static bool warned, shutting_down;
    int mv = battery_mv;
    if (!mv || shutting_down) return;
    if (mv >= ON_POWER_MV) {
        warned = false;
        return;
    }
    if (brew_ui_busy() || manual_timer_busy()) return;
    if (mv < BATTERY_EMPTY_MV && !brew_ui_unsaved()) { // also from the dark screen
        shutting_down = true;
        show_card("Battery empty", "Turning off to protect the battery. Charge it, then press RESET "
                  "or switch the battery off and on.", false);
        lv_timer_set_repeat_count(lv_timer_create(power_down, 10000, NULL), 1);
    } else if (mv < BATTERY_WARN_MV && !warned && state == AWAKE) { // else on the next wake
        warned = true;
        show_card("Battery low", "Plug in the Console soon. It turns itself off when the battery is empty.", true);
        audio_cue(CUE_SCALE_LOST); // the falling warning tone
    }
}

// LVGL timer, 1 s, in the LVGL task.
static void next_backdrop(void);

static void tick(lv_timer_t *t)
{
    (void)t;
    update_battery();
    check_battery();
    int64_t now_ms = esp_timer_get_time() / 1000;
    switch (state) {
    case AWAKE:
        // Never during a brew: the screen is the brew guide.
        if (saver_min[saver_idx] && lv_display_get_inactive_time(NULL) >= saver_min[saver_idx] * 60000u &&
            !brew_ui_busy() && !manual_timer_busy()) {
            back_to = lv_screen_active();
            next_backdrop();
            update_clock();
            lv_screen_load(saver);
            bsp_display_brightness_set(SAVER_BRIGHTNESS < brightness ? SAVER_BRIGHTNESS : brightness);
            saver_since_ms = now_ms;
            state = SAVER;
            set_idle(true);
            ESP_LOGI(TAG, "Screensaver on");
        }
        break;
    case SAVER:
        update_clock();
        if (off_min[off_idx] && now_ms - saver_since_ms >= off_min[off_idx] * 60000LL) {
            bsp_display_brightness_set(0);
            state = DARK;
            ESP_LOGI(TAG, "Screen off");
        }
        break;
    case DARK:
        break;
    }
}

// A different picture from ASSET_DIR/saver each time the screensaver starts. With no card or no
// pictures, the clock sits on the plain ground as before.
static void next_backdrop(void)
{
    DIR *dir = opendir(ASSET_DIR "/saver");
    if (dir == NULL) return;
    char names[16][40];
    unsigned n = 0;
    struct dirent *e;
    while ((e = readdir(dir)) != NULL && n < 16) {
        size_t len = strlen(e->d_name);
        if (len > 4 && len < sizeof(names[0]) && !strcasecmp(e->d_name + len - 4, ".bin")) strcpy(names[n++], e->d_name);
    }
    closedir(dir);
    if (n == 0) return;
    char path[96];
    snprintf(path, sizeof(path), ASSET_DIR "/saver/%s", names[backdrop_next++ % n]);
    lv_image_dsc_t *image = asset_image_load(path);
    if (image == NULL) return;
    lv_image_set_src(backdrop, image);
    asset_image_free(backdrop_image); // after the switch: LVGL no longer points at it
    backdrop_image = image;
}

static void build_saver(void)
{
    saver = new_screen();
    backdrop = lv_image_create(saver); // first child: drawn under the clock
    lv_obj_set_size(backdrop, LV_PCT(100), LV_PCT(100));
    lv_image_set_inner_align(backdrop, LV_IMAGE_ALIGN_COVER);
    clock_label = text(saver, &icb_clock_180, C_INK);
    lv_obj_align(clock_label, LV_ALIGN_CENTER, 0, -40);
    date_label = text(saver, &icb_ui_28, C_MUTED);
    lv_obj_align(date_label, LV_ALIGN_TOP_MID, 0, 300);
    lv_obj_t *hint = text(saver, &icb_small_20, C_MUTED);
    lv_label_set_text(hint, "Tap to wake");
    lv_obj_set_style_text_opa(hint, LV_OPA_70, 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -24);
    // CLICKED fires on release, so the waking tap never reaches the screen underneath.
    lv_obj_add_event_cb(saver, wake, LV_EVENT_CLICKED, NULL);
}

// ---- Settings screen rows and the Display panel ----

static void slider_changed(lv_event_t *e)
{
    lv_obj_t *s = lv_event_get_target(e);
    if (s == volume_slider) {
        audio_set_volume(lv_slider_get_value(s));
        return;
    }
    brightness = lv_slider_get_value(s);
    if (state == AWAKE) bsp_display_brightness_set(brightness);
}

static void slider_released(lv_event_t *e)
{
    if (lv_event_get_target(e) == volume_slider) audio_cue(CUE_TEST); // hear the new level
    save_settings(); // on release, not per step: NVS writes wear the flash
}

static lv_obj_t *slider(lv_obj_t *parent, int y, const char *label, int min, int value)
{
    lv_obj_t *l = text(parent, &icb_ui_28, C_INK);
    lv_label_set_text(l, label);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 24, y + 24);
    lv_obj_t *s = lv_slider_create(parent);
    lv_obj_set_size(s, 480, 30);
    lv_obj_align(s, LV_ALIGN_TOP_RIGHT, -44, y + 25); // room for the knob
    lv_obj_set_ext_click_area(s, 20);
    lv_slider_set_range(s, min, 100);
    lv_slider_set_value(s, value, LV_ANIM_OFF);
    lv_obj_add_event_cb(s, slider_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s, slider_released, LV_EVENT_RELEASED, NULL);
    return s;
}

static void go_to(lv_event_t *e)
{
    lv_screen_load(lv_event_get_user_data(e));
}

static lv_obj_t *segments(lv_obj_t *parent, int y, const char *label, const char *const map[])
{
    lv_obj_t *l = text(parent, &icb_ui_28, C_INK);
    lv_label_set_text(l, label);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 24, y + 24);
    lv_obj_t *m = lv_buttonmatrix_create(parent);
    lv_buttonmatrix_set_map(m, map);
    lv_buttonmatrix_set_button_ctrl_all(m, LV_BUTTONMATRIX_CTRL_CHECKABLE);
    lv_buttonmatrix_set_one_checked(m, true);
    lv_obj_set_size(m, 520, 80);
    lv_obj_align(m, LV_ALIGN_TOP_RIGHT, -24, y);
    lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(m, 2, 0);
    lv_obj_set_style_border_color(m, lv_color_hex(C_HAIRLINE), 0);
    lv_obj_set_style_radius(m, 12, 0);
    lv_obj_set_style_clip_corner(m, true, 0);
    lv_obj_set_style_pad_all(m, 0, 0);
    lv_obj_set_style_pad_gap(m, 0, 0);
    lv_obj_set_style_radius(m, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(m, lv_color_hex(C_SURFACE), LV_PART_ITEMS);
    lv_obj_set_style_border_width(m, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(m, lv_color_hex(C_HAIRLINE), LV_PART_ITEMS);
    int n = 0;
    while (map[n][0]) ++n;
    lv_obj_set_style_text_font(m, n >= 5 ? &icb_small_20 : &icb_ui_28, LV_PART_ITEMS); // "15 min" x5 overflowed at 28 px
    lv_obj_set_style_text_color(m, lv_color_hex(C_INK), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(m, lv_color_hex(C_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(m, lv_color_hex(C_GROUND), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_add_event_cb(m, option_changed, LV_EVENT_VALUE_CHANGED, NULL);
    return m;
}

static void build_panel(void)
{
    panel = new_screen();
    lv_obj_t *back = lv_button_create(panel);
    lv_obj_set_size(back, 150, 64);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    brand_outline(back);
    lv_obj_t *l = lv_label_create(back);
    lv_label_set_text(l, "Back");
    lv_obj_center(l);
    lv_obj_add_event_cb(back, go_to, LV_EVENT_CLICKED, settings_screen);
    l = text(panel, &icb_title_36, C_INK);
    lv_label_set_text(l, "Display");
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 24);

    saver_matrix = segments(panel, 110, "Screensaver", saver_map);
    off_matrix = segments(panel, 210, "Screen off", off_map);
    lv_buttonmatrix_set_button_ctrl(saver_matrix, saver_idx, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_button_ctrl(off_matrix, off_idx, LV_BUTTONMATRIX_CTRL_CHECKED);

    battery_line = text(panel, &icb_small_20, C_MUTED);
    lv_label_set_text(battery_line, "Battery: no reading yet");
    lv_obj_align(battery_line, LV_ALIGN_TOP_LEFT, 24, 444);
}

void display_ui_build_clock_row(lv_obj_t *parent, int y)
{
    hours_matrix = segments(parent, y, "Clock", hours_map);
    lv_buttonmatrix_set_button_ctrl(hours_matrix, clock_12h, LV_BUTTONMATRIX_CTRL_CHECKED);
}

void display_ui_build(lv_obj_t *settings, lv_obj_t *home)
{
    settings_screen = settings;
    home_screen = home;
    build_panel();
    build_saver();
    build_battery();
    bright_slider = slider(settings, 90, "Brightness", 10, brightness); // 10: never fully dark
    volume_slider = slider(settings, 160, "Cue volume", 0, audio_volume());
    lv_obj_t *b = lv_button_create(settings);
    brand_outline(b);
    lv_obj_set_size(b, 360, 64);
    lv_obj_align(b, LV_ALIGN_TOP_MID, -190, 330); // 2 x 2 with My brewers, Connections, Diagnostics
    lv_obj_add_event_cb(b, go_to, LV_EVENT_CLICKED, panel);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, "Display");
    lv_obj_center(l);
    lv_timer_create(tick, 1000, NULL);
}
