#include "push.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "assets.h"
#include "brand.h"
#include "brew_ui.h"
#include "display_ui.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "mdns.h"
#include "lvgl_private.h" // lv_obj_get_ext_draw_size, to place top-layer snapshots

extern bool manual_timer_busy(void);

#define FILE_MAX (4 * 1024 * 1024)
#define CHUNK 4096

static const char *TAG = "push";
static lv_obj_t *overlay, *overlay_text;

// ---- On-screen notice; it also swallows touches so no brew starts mid-update ----

static bool begin_exclusive(const char *what)
{
    if (bsp_display_lock(1000) != ESP_OK) return false;
    bool busy = brew_ui_busy() || brew_ui_unsaved() || manual_timer_busy();
    if (!busy) {
        overlay = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(overlay);
        lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(overlay, lv_color_hex(C_GROUND), 0);
        lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
        overlay_text = lv_label_create(overlay);
        lv_obj_set_style_text_font(overlay_text, &icb_title_36, 0);
        lv_obj_set_style_text_color(overlay_text, lv_color_hex(C_INK), 0);
        lv_label_set_text(overlay_text, what);
        lv_obj_center(overlay_text);
    }
    bsp_display_unlock();
    return !busy;
}

static void notice(const char *text)
{
    if (overlay && bsp_display_lock(100) == ESP_OK) { // busy display: skip this update
        lv_label_set_text(overlay_text, text);
        bsp_display_unlock();
    }
}

static void end_exclusive(void)
{
    if (bsp_display_lock(0) == ESP_OK) {
        lv_obj_delete(overlay);
        overlay = NULL;
        bsp_display_unlock();
    }
}

static void restart_cb(void *arg)
{
    (void)arg;
    esp_restart();
}

static void restart_soon(void) // after the HTTP reply has gone out
{
    static esp_timer_handle_t t;
    const esp_timer_create_args_t args = {.callback = restart_cb, .name = "restart"};
    if (t == NULL) esp_timer_create(&args, &t);
    esp_timer_start_once(t, 500 * 1000);
}

// ---- Requests ----

static bool authorized(httpd_req_t *req)
{
#ifdef PUSH_TOKEN
    static const char want[] = PUSH_TOKEN;
    char got[64] = {0};
    httpd_req_get_hdr_value_str(req, "X-Console-Token", got, sizeof(got));
    unsigned diff = strlen(got) != sizeof(want) - 1;
    for (size_t i = 0; i < sizeof(want) - 1 && i < sizeof(got); ++i) diff |= got[i] ^ want[i];
    if (diff == 0) return true;
#endif
    httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Wrong or missing X-Console-Token");
    return false;
}

static esp_err_t reply(httpd_req_t *req, const char *status, const char *text)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, text);
}

// Reads the body in chunks into sink(); false if the client stops or sink fails.
static bool receive(httpd_req_t *req, char *buf, bool (*sink)(void *ctx, const char *data, int n, size_t done),
                    void *ctx)
{
    size_t done = 0;
    int timeouts = 0;
    while (done < req->content_len) {
        size_t want = req->content_len - done < CHUNK ? req->content_len - done : CHUNK;
        int n = httpd_req_recv(req, buf, want);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
        if (n <= 0) return false;
        timeouts = 0;
        done += n;
        if (!sink(ctx, buf, n, done)) return false;
    }
    return true;
}

static esp_err_t info_get(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char text[200];
    snprintf(text, sizeof(text), "version %s\nslot %s\nbattery_mv %d\nfree_internal %u\nfree_psram %u\n",
             esp_app_get_description()->version, esp_ota_get_running_partition()->label,
             display_ui_battery_mv(), // 0 = no reading yet
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    return reply(req, "200 OK", text);
}

// ---- Screenshot: the active screen plus whatever floats on the top layer (battery, notices) ----

static void blend_onto(uint16_t *dst, const lv_draw_buf_t *src, int32_t x0, int32_t y0)
{
    for (int32_t y = 0; y < src->header.h; ++y) {
        int32_t dy = y0 + y;
        if (dy < 0 || dy >= BSP_LCD_V_RES) continue;
        const uint8_t *row = src->data + y * src->header.stride;
        for (int32_t x = 0; x < src->header.w; ++x) {
            int32_t dx = x0 + x;
            const uint8_t *p = row + x * 4; // ARGB8888 in memory: B, G, R, A
            if (dx < 0 || dx >= BSP_LCD_H_RES || p[3] == 0) continue;
            uint16_t *d = &dst[dy * BSP_LCD_H_RES + dx];
            unsigned a = p[3], r = (*d >> 11) << 3, g = ((*d >> 5) & 0x3f) << 2, b = (*d & 0x1f) << 3;
            r = (p[2] * a + r * (255 - a)) / 255, g = (p[1] * a + g * (255 - a)) / 255, b = (p[0] * a + b * (255 - a)) / 255;
            *d = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }
}

static esp_err_t screenshot_get(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    if (bsp_display_lock(1000) != ESP_OK) return reply(req, "503 Service Unavailable", "Display busy");
    lv_draw_buf_t *shot = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    if (shot && (shot->header.w != BSP_LCD_H_RES || shot->header.h != BSP_LCD_V_RES ||
                 shot->header.stride != BSP_LCD_H_RES * 2)) {
        lv_draw_buf_destroy(shot); // screen mid-animation or scrolled; refuse rather than send a skewed image
        shot = NULL;
    }
    lv_obj_t *top = lv_layer_top();
    for (uint32_t i = 0; shot && i < lv_obj_get_child_count(top); ++i) {
        lv_obj_t *child = lv_obj_get_child(top, i);
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_draw_buf_t *part = lv_snapshot_take(child, LV_COLOR_FORMAT_ARGB8888);
        if (!part) continue;
        int32_t ext = lv_obj_get_ext_draw_size(child); // the snapshot is grown by this on each side
        lv_area_t at;
        lv_obj_get_coords(child, &at);
        blend_onto((uint16_t *)shot->data, part, at.x1 - ext, at.y1 - ext);
        lv_draw_buf_destroy(part);
    }
    bsp_display_unlock();
    if (!shot) return reply(req, "503 Service Unavailable", "Snapshot failed (out of memory?)");
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "X-Format", "rgb565le 800x480");
    esp_err_t err = ESP_OK;
    size_t size = BSP_LCD_H_RES * BSP_LCD_V_RES * 2;
    for (size_t off = 0; off < size && err == ESP_OK; off += CHUNK)
        err = httpd_resp_send_chunk(req, (const char *)shot->data + off, size - off < CHUNK ? size - off : CHUNK);
    if (err != ESP_OK) ESP_LOGW(TAG, "Screenshot send failed: %s", esp_err_to_name(err));
    if (err == ESP_OK) httpd_resp_send_chunk(req, NULL, 0);
    lv_draw_buf_destroy(shot);
    return err;
}

// ---- Remote tap: a second pointer that only this server moves, for scripted screenshot tours ----

static lv_indev_t *remote;
static lv_point_t remote_at;
static volatile bool remote_down;

static void remote_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    data->point = remote_at;
    data->state = remote_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static esp_err_t tap_post(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char query[48], x[8], y[8], ms[8] = "120"; // ms: press length; ~1500 for "Hold to ..." buttons
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, "x", x, sizeof(x)) != ESP_OK ||
        httpd_query_key_value(query, "y", y, sizeof(y)) != ESP_OK)
        return reply(req, "400 Bad Request", "Need ?x=&y=[&ms=]");
    httpd_query_key_value(query, "ms", ms, sizeof(ms));
    int hold = atoi(ms);
    if (hold < 50 || hold > 5000) return reply(req, "400 Bad Request", "ms must be 50-5000");
    int px = atoi(x), py = atoi(y);
    if (px < 0 || px >= BSP_LCD_H_RES || py < 0 || py >= BSP_LCD_V_RES) return reply(req, "400 Bad Request", "Off screen");
    if (bsp_display_lock(1000) != ESP_OK) return reply(req, "503 Service Unavailable", "Display busy");
    if (!remote) {
        remote = lv_indev_create();
        lv_indev_set_type(remote, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(remote, remote_read);
    }
    remote_at = (lv_point_t){px, py};
    remote_down = true;
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(hold)); // default 120: a few indev reads, short of a long press
    remote_down = false;
    vTaskDelay(pdMS_TO_TICKS(400)); // let the screen settle before the caller screenshots
    return reply(req, "200 OK", "tapped\n");
}

typedef struct {
    esp_ota_handle_t ota;
    size_t total, shown;
} ota_ctx_t;

static bool ota_sink(void *ctx, const char *data, int n, size_t done)
{
    ota_ctx_t *o = ctx;
    if (esp_ota_write(o->ota, data, n) != ESP_OK) return false;
    size_t pct = done * 100 / o->total;
    if (pct >= o->shown + 5) {
        char text[48];
        snprintf(text, sizeof(text), "Installing update %u %%", (unsigned)pct);
        notice(text);
        o->shown = pct;
    }
    return true;
}

static esp_err_t firmware_post(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    if (slot == NULL || req->content_len == 0 || req->content_len > slot->size)
        return reply(req, "400 Bad Request", "No free slot, or the image is empty or too big\n");
    if (!begin_exclusive("Installing update")) return reply(req, "409 Conflict", "Busy: a brew or timer is running\n");
    ota_ctx_t o = {.total = req->content_len};
    char *buf = malloc(CHUNK);
    esp_err_t err = buf ? esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &o.ota) : ESP_ERR_NO_MEM;
    if (err == ESP_OK) {
        bool got = receive(req, buf, ota_sink, &o);
        // esp_ota_end checks the image and its signature against the running app's key.
        err = got ? esp_ota_end(o.ota) : ESP_FAIL;
        if (!got) esp_ota_abort(o.ota);
    }
    free(buf);
    if (err == ESP_OK) err = esp_ota_set_boot_partition(slot);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Update refused: %s", esp_err_to_name(err));
        end_exclusive();
        char text[96];
        snprintf(text, sizeof(text), "Update refused: %s\n", esp_err_to_name(err));
        return reply(req, "400 Bad Request", text);
    }
    ESP_LOGI(TAG, "Update written to %s; restarting", slot->label);
    notice("Restarting");
    reply(req, "200 OK", "Installed; restarting\n");
    restart_soon();
    return ESP_OK;
}

typedef enum { ACCESS_WRITE, ACCESS_DELETE, ACCESS_READ } access_t;

// ASSET_DIR/<rel>; rel uses only [A-Za-z0-9._-] and '/', no "..", no empty parts.
static bool asset_path(httpd_req_t *req, char *path, size_t size, access_t access)
{
    const char *rel = req->uri + strlen("/files/");
    size_t len = strlen(rel);
    if (access == ACCESS_READ && len && rel[len - 1] == '/') --len; // "brews/" lists the folder
    if ((len == 0 && access != ACCESS_READ) || len > 96 || rel[0] == '/' || strstr(rel, "..") || strstr(rel, "//"))
        return false;
    for (size_t i = 0; i < len; ++i)
        if (!(isalnum((unsigned char)rel[i]) || strchr("._-/", rel[i]))) return false;
    // Assets are writable; saved brews may only be read or deleted, never overwritten (FAT aliases too).
    bool asset = !strncmp(rel, "brewers/", 8) || !strncmp(rel, "saver/", 6) || !strncmp(rel, "recipes/", 8);
    if (access == ACCESS_WRITE && !asset) return false;
    if (access == ACCESS_DELETE && !asset && strncmp(rel, "brews/", 6)) return false;
    snprintf(path, size, ASSET_DIR "%s%.*s", len ? "/" : "", (int)len, rel);
    return true;
}

// A folder: one "name size" line per entry ("name/" for folders). A file: its bytes.
static esp_err_t file_get(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char path[160];
    if (!asset_path(req, path, sizeof(path), ACCESS_READ)) return reply(req, "400 Bad Request", "Bad file name\n");
    struct stat st;
    if (stat(path, &st) != 0) return reply(req, "404 Not Found", "No such file\n");
    static char buf[CHUNK]; // httpd runs one handler at a time; keeps 4 KB off its 8 KB stack
    esp_err_t err = ESP_OK;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (!d) return reply(req, "500 Internal Server Error", "Cannot open folder\n");
        httpd_resp_set_type(req, "text/plain");
        for (struct dirent *e; err == ESP_OK && (e = readdir(d));) {
            char full[sizeof(path) + 1 + sizeof(e->d_name)];
            snprintf(full, sizeof(full), "%s/%s", path, e->d_name);
            struct stat es = {0};
            stat(full, &es);
            int n = snprintf(buf, sizeof(buf), "%s%s %ld\n", e->d_name, S_ISDIR(es.st_mode) ? "/" : "", (long)es.st_size);
            err = httpd_resp_send_chunk(req, buf, n);
        }
        closedir(d);
    } else {
        FILE *f = fopen(path, "rb");
        if (!f) return reply(req, "500 Internal Server Error", "Cannot open file\n");
        httpd_resp_set_type(req, "application/octet-stream");
        for (size_t n; err == ESP_OK && (n = fread(buf, 1, sizeof(buf), f)) > 0;) err = httpd_resp_send_chunk(req, buf, n);
        fclose(f);
    }
    if (err == ESP_OK) httpd_resp_send_chunk(req, NULL, 0);
    return err;
}

static bool file_sink(void *ctx, const char *data, int n, size_t done)
{
    (void)done;
    return fwrite(data, 1, n, ctx) == (size_t)n;
}

static esp_err_t file_put(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char path[160], part[168];
    if (!asset_path(req, path, sizeof(path), ACCESS_WRITE)) return reply(req, "400 Bad Request", "Bad file name\n");
    if (req->content_len > FILE_MAX) return reply(req, "413 Content Too Large", "File too big\n");
    for (char *s = path + strlen(BSP_SD_MOUNT_POINT) + 1; (s = strchr(s, '/')); ++s) { // make folders
        *s = 0;
        if (mkdir(path, 0755) != 0 && errno != EEXIST) {
            *s = '/';
            return reply(req, "500 Internal Server Error", "Cannot create folder (no card?)\n");
        }
        *s = '/';
    }
    snprintf(part, sizeof(part), "%s.part", path); // a cut-off upload never replaces a good file
    FILE *f = fopen(part, "wb");
    char *buf = malloc(CHUNK);
    bool ok = f && buf && receive(req, buf, file_sink, f);
    free(buf);
    if (f) ok = fclose(f) == 0 && ok;
    if (ok) {
        unlink(path);
        ok = rename(part, path) == 0;
    }
    if (!ok) {
        unlink(part);
        return reply(req, "500 Internal Server Error", "Write failed\n");
    }
    ESP_LOGI(TAG, "Wrote %s (%u bytes)", path, (unsigned)req->content_len);
    return reply(req, "200 OK", "Saved\n");
}

static esp_err_t file_delete(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char path[160];
    if (!asset_path(req, path, sizeof(path), ACCESS_DELETE)) return reply(req, "400 Bad Request", "Bad file name\n");
    if (unlink(path) != 0) return reply(req, "404 Not Found", "No such file\n");
    ESP_LOGI(TAG, "Deleted %s", path);
    return reply(req, "200 OK", "Deleted\n");
}

static esp_err_t restart_post(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    if (!begin_exclusive("Restarting")) return reply(req, "409 Conflict", "Busy: a brew or timer is running\n");
    reply(req, "200 OK", "Restarting\n");
    restart_soon();
    return ESP_OK;
}

void push_start(void)
{
#ifndef PUSH_TOKEN
    ESP_LOGI(TAG, "Developer push server not built in (CONFIG_COFFEE_DEV_PUSH)");
    return;
#endif
    // coffee-console.local: push.py finds the board when the router hands it a new IP.
    if (mdns_init() != ESP_OK || mdns_hostname_set("coffee-console") != ESP_OK)
        ESP_LOGW(TAG, "mDNS failed; reach the board by its IP");
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_uri_handlers = 12; // 8 in use; the default is exactly 8
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.recv_wait_timeout = 10;
    httpd_handle_t server;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server failed to start");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/info", .method = HTTP_GET, .handler = info_get},
        {.uri = "/firmware", .method = HTTP_POST, .handler = firmware_post},
        {.uri = "/files/*", .method = HTTP_PUT, .handler = file_put},
        {.uri = "/files/*", .method = HTTP_DELETE, .handler = file_delete},
        {.uri = "/files/*", .method = HTTP_GET, .handler = file_get},
        {.uri = "/restart", .method = HTTP_POST, .handler = restart_post},
        {.uri = "/screenshot", .method = HTTP_GET, .handler = screenshot_get},
        {.uri = "/tap", .method = HTTP_POST, .handler = tap_post},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); ++i) httpd_register_uri_handler(server, &uris[i]);
    ESP_LOGI(TAG, "Listening on port 80; running %s from %s", esp_app_get_description()->version,
             esp_ota_get_running_partition()->label);
}

void push_confirm_boot(void)
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "New firmware confirmed; no rollback");
    }
}
