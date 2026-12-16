#include "connect_ui.h"
#include "icb_account.h"

#include <stdio.h>
#include <string.h>

#include "brand.h"
#include "display_ui.h"
#include "esp_log.h"
#include "network_test.h"
#include "scale.h"

// Settings > Connections: Wi-Fi network, the remembered scale, clock format.
#define NETS_MAX 20

static const char *TAG = "connect";
static lv_obj_t *conn, *nets, *pass;
static lv_obj_t *wifi_line, *scale_line, *time_line, *forget;
static lv_obj_t *net_list, *net_status;
static lv_obj_t *pass_title, *pass_area;
static char chosen[33];
static wifi_ap_record_t found[NETS_MAX];
static bool scanning;

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *s)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, s);
    return l;
}

static lv_obj_t *button(lv_obj_t *parent, const char *label, int w, lv_event_cb_t cb, void *data)
{
    lv_obj_t *b = lv_button_create(parent);
    brand_outline(b);
    lv_obj_set_size(b, w, 64);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, label);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
    return b;
}

static void go_to(lv_event_t *e)
{
    lv_screen_load(lv_event_get_user_data(e));
}

static lv_obj_t *new_screen(const char *title, lv_obj_t *back_to)
{
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(button(s, "Back", 150, go_to, back_to), LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_t *t = text(s, &icb_title_36, C_INK, title);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 24);
    return s;
}

// ---- Connections ----

static void pick(lv_event_t *e);

static void forget_clicked(lv_event_t *e)
{
    (void)e;
    scale_forget();
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    lv_obj_t *s = lv_screen_active();
    if (s == conn) {
        char wifi[96], clock[64], ssid[33], line[160];
        network_test_status(wifi, sizeof(wifi), clock, sizeof(clock));
        const char *state = strncmp(wifi, "Wi-Fi: ", 7) ? wifi : wifi + 7;
        if (network_ssid(ssid, sizeof(ssid))) snprintf(line, sizeof(line), "%s - %s", ssid, state);
        else snprintf(line, sizeof(line), "%s", state);
        lv_label_set_text(wifi_line, line);
        lv_label_set_text(time_line, clock);
        scale_state_t sc;
        scale_get(&sc);
        lv_label_set_text(scale_line, sc.connected ? "Felicita connected"
                                      : sc.remembered ? "Looking for your Felicita"
                                                      : "Not paired: the first Felicita found pairs");
        lv_obj_set_state(forget, LV_STATE_DISABLED, !sc.remembered);
    }
    if (!scanning) return; // collected even after Back: reconnecting waits for it
    int n = network_scan_results(found, NETS_MAX);
    if (n < 0) return;
    scanning = false;
    lv_obj_clean(net_list);
    int shown = 0;
    for (int i = 0; i < n; ++i) {
        const char *ssid = (const char *)found[i].ssid;
        bool dup = ssid[0] == 0; // hidden networks can't be picked by name
        for (int j = 0; j < i && !dup; ++j) dup = !strcmp(ssid, (const char *)found[j].ssid);
        if (dup) continue;
        char label[64];
        snprintf(label, sizeof(label), "%s%s", ssid, found[i].authmode == WIFI_AUTH_OPEN ? "  (open)" : "");
        lv_obj_t *b = button(net_list, label, 740, pick, &found[i]);
        brand_card(b);
        lv_label_set_long_mode(lv_obj_get_child(b, 0), LV_LABEL_LONG_DOT);
        lv_obj_set_width(lv_obj_get_child(b, 0), 700);
        ++shown;
    }
    lv_label_set_text(net_status, shown ? "Tap your network" : "No networks found");
}

// ---- Choose network ----

static void scan(lv_event_t *e)
{
    (void)e;
    lv_obj_clean(net_list);
    esp_err_t err = network_scan_start();
    scanning = err == ESP_OK;
    lv_label_set_text(net_status, scanning ? "Looking for networks..." : "Wi-Fi is busy; tap Scan again in a moment");
    if (!scanning) ESP_LOGW(TAG, "Scan: %s", esp_err_to_name(err));
}

static void open_nets(lv_event_t *e)
{
    lv_screen_load(nets);
    scan(e);
}

static void join(const char *password)
{
    esp_err_t err = network_join(chosen, password);
    if (err != ESP_OK) { // stay on this screen and say so
        ESP_LOGE(TAG, "Join: %s", esp_err_to_name(err));
        lv_label_set_text(net_status, "Could not save that network; try again");
        lv_label_set_text(pass_title, "Not saved; tap Join again");
        return;
    }
    lv_screen_load(conn); // its Wi-Fi line shows connecting, then the address or a failure
}

static void pick(lv_event_t *e)
{
    const wifi_ap_record_t *ap = lv_event_get_user_data(e);
    strlcpy(chosen, (const char *)ap->ssid, sizeof(chosen));
    if (ap->authmode == WIFI_AUTH_OPEN) {
        join("");
        return;
    }
    lv_label_set_text_fmt(pass_title, "Password for %s", chosen);
    lv_textarea_set_text(pass_area, "");
    lv_screen_load(pass);
}

// ---- Password ----

static void show_clicked(lv_event_t *e)
{
    lv_obj_t *l = lv_obj_get_child(lv_event_get_target(e), 0);
    bool hidden = lv_textarea_get_password_mode(pass_area);
    lv_textarea_set_password_mode(pass_area, !hidden);
    lv_label_set_text(l, hidden ? "Hide" : "Show");
}

static void join_clicked(lv_event_t *e)
{
    (void)e;
    join(lv_textarea_get_text(pass_area));
}

static void build_pass(void)
{
    pass = new_screen("", nets);
    pass_title = lv_obj_get_child(pass, 1);
    lv_obj_set_width(pass_title, 560);
    lv_label_set_long_mode(pass_title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(pass_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(pass_title, LV_ALIGN_TOP_MID, 60, 24);
    pass_area = lv_textarea_create(pass);
    lv_textarea_set_one_line(pass_area, true);
    lv_textarea_set_password_mode(pass_area, true);
    lv_textarea_set_password_bullet(pass_area, "*"); // the default bullet isn't in the ASCII fonts
    lv_textarea_set_max_length(pass_area, 63);       // WPA2 passphrase limit
    lv_obj_set_style_text_font(pass_area, &icb_ui_28, 0);
    lv_obj_set_style_text_color(pass_area, lv_color_hex(C_INK), 0);
    lv_obj_set_style_bg_color(pass_area, lv_color_hex(C_SURFACE), 0);
    lv_obj_set_style_border_color(pass_area, lv_color_hex(C_HAIRLINE), 0);
    lv_obj_set_size(pass_area, 440, 64);
    lv_obj_align(pass_area, LV_ALIGN_TOP_LEFT, 24, 96);
    lv_obj_add_state(pass_area, LV_STATE_FOCUSED); // shows the cursor
    lv_obj_align(button(pass, "Show", 140, show_clicked, NULL), LV_ALIGN_TOP_LEFT, 480, 96);
    lv_obj_t *j = button(pass, "Join", 140, join_clicked, NULL);
    lv_obj_set_style_bg_color(j, lv_color_hex(C_PRIMARY), 0); // the main action: filled
    lv_obj_set_style_bg_opa(j, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(j, lv_color_hex(C_ON_PRIMARY), 0);
    lv_obj_align(j, LV_ALIGN_TOP_RIGHT, -24, 96);
    brand_keyboard(pass, pass_area, 300);
}

void connect_ui_build(lv_obj_t *settings)
{
    conn = new_screen("Connections", settings);
    lv_obj_t *l = text(conn, &icb_ui_28, C_INK, "Wi-Fi");
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 24, 104);
    wifi_line = text(conn, &icb_small_20, C_MUTED, "");
    lv_obj_set_width(wifi_line, 500);
    lv_label_set_long_mode(wifi_line, LV_LABEL_LONG_DOT);
    lv_obj_align(wifi_line, LV_ALIGN_TOP_LEFT, 24, 140);
    lv_obj_align(button(conn, "Change", 220, open_nets, NULL), LV_ALIGN_TOP_RIGHT, -24, 100);
    l = text(conn, &icb_ui_28, C_INK, "Scale");
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 24, 204);
    scale_line = text(conn, &icb_small_20, C_MUTED, "");
    lv_obj_align(scale_line, LV_ALIGN_TOP_LEFT, 24, 240);
    forget = button(conn, "Forget scale", 220, forget_clicked, NULL);
    lv_obj_align(forget, LV_ALIGN_TOP_RIGHT, -24, 200);
    display_ui_build_clock_row(conn, 296);
    time_line = text(conn, &icb_small_20, C_MUTED, "");
    lv_obj_align(time_line, LV_ALIGN_TOP_LEFT, 24, 400);

    nets = new_screen("Choose network", conn);
    lv_obj_align(button(nets, "Scan again", 200, scan, NULL), LV_ALIGN_TOP_RIGHT, -16, 16);
    net_status = text(nets, &icb_small_20, C_MUTED, "");
    lv_obj_align(net_status, LV_ALIGN_TOP_LEFT, 24, 92);
    net_list = lv_obj_create(nets);
    lv_obj_remove_style_all(net_list);
    lv_obj_set_size(net_list, 760, 350);
    lv_obj_align(net_list, LV_ALIGN_TOP_MID, 0, 124);
    lv_obj_set_flex_flow(net_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(net_list, 10, 0);
    lv_obj_set_scroll_dir(net_list, LV_DIR_VER);
    build_pass();
    icb_account_build(conn);

    lv_obj_t *b = button(settings, "Connections", 360, go_to, conn);
    lv_obj_align(b, LV_ALIGN_TOP_MID, -190, 404); // 2 x 2 with Display, My brewers, Diagnostics
    lv_timer_create(refresh, 1000, NULL);
}
