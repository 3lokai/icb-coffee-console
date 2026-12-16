#include "scale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"

#include "flow.h"
#include "scale_protocols.h"

// Felicita over BLE; protocol in docs/felicita-protocol.md. The Console owns the
// connection (docs/adr-001-scale-topology.md). The first Felicita found by name is
// remembered in NVS; after that only that address is used. Any drop -> rescan.
static const char *TAG = "scale";
#define SCALE_QUIET_US 10000000 // calibration knob: connected with no frames this long -> reconnect
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static char felicita_name[32];
static int felicita_rssi;
static int64_t felicita_seen_us;
static int64_t felicita_logged_us;
static unsigned other_reports;
static bool scanning;
static volatile bool idle; // screen off: no scanning, the radio sleeps
static uint8_t own_addr_type;
static uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t ffe1_handle;
static bool subscribed;
static ble_addr_t remembered;
static bool has_remembered;
static unsigned frames, frames_reported, connects;
static int64_t rate_since_us, last_frame_us;
static int centigrams, battery;
static char unit[3];
static bool tare_pending;
static flow_t flow;

static void start_scan(void);

static void addr_to_str(const ble_addr_t *addr, char *out)
{
    const uint8_t *v = addr->val; // NimBLE stores little-endian.
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", v[5], v[4], v[3], v[2], v[1], v[0]);
}

static void remember(const ble_addr_t *addr)
{
    nvs_handle_t nvs;
    if (nvs_open("scale", NVS_READWRITE, &nvs) != ESP_OK) return;
    if (nvs_set_blob(nvs, "addr", addr, sizeof(*addr)) == ESP_OK) nvs_commit(nvs);
    nvs_close(nvs);
    remembered = *addr;
    has_remembered = true;
    ESP_LOGI(TAG, "Remembered scale address");
}

static void load_remembered(void)
{
    nvs_handle_t nvs;
    size_t len = sizeof(remembered);
    if (nvs_open("scale", NVS_READONLY, &nvs) != ESP_OK) return;
    has_remembered = nvs_get_blob(nvs, "addr", &remembered, &len) == ESP_OK && len == sizeof(remembered);
    nvs_close(nvs);
}

static void on_frame(const uint8_t *d, uint16_t len)
{
    if (frames < 3) ESP_LOG_BUFFER_HEX_LEVEL(TAG, d, len, ESP_LOG_DEBUG);
    scale_sample_t sample;
    if (!scale_proto_decode(SCALE_PROTO_FELICITA, d, len, &sample)) return;
    const int value = sample.centigrams;
    const int64_t now = esp_timer_get_time();
    const float grams = value / 100.0f;
    portENTER_CRITICAL(&lock);
    ++frames;
    last_frame_us = now;
    centigrams = value;
    memcpy(unit, sample.unit, sizeof unit);
    battery = sample.battery_pct;
    if (tare_pending && abs(value) < 100) { // Tare landed: drop pre-tare history so flow doesn't spike.
        flow_reset(&flow);
        tare_pending = false;
    }
    flow_add(&flow, now / 1000, grams);
    portEXIT_CRITICAL(&lock);
}

static int cccd_written(uint16_t h, const struct ble_gatt_error *error, struct ble_gatt_attr *attr, void *arg)
{
    (void)h; (void)attr; (void)arg;
    subscribed = error->status == 0;
    ESP_LOGI(TAG, "Subscribe to FFE1: %s (status %d)", subscribed ? "OK" : "FAILED", error->status);
    if (subscribed && !has_remembered) {
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(h, &desc) == 0) remember(&desc.peer_id_addr);
    }
    return 0;
}

static int dsc_found(uint16_t h, const struct ble_gatt_error *error, uint16_t chr_val_handle,
                     const struct ble_gatt_dsc *dsc, void *arg)
{
    (void)chr_val_handle; (void)arg;
    if (error->status != 0) {
        if (!subscribed && error->status == BLE_HS_EDONE) ESP_LOGE(TAG, "FFE1 has no CCCD");
        return 0;
    }
    if (ble_uuid_cmp(&dsc->uuid.u, BLE_UUID16_DECLARE(BLE_GATT_DSC_CLT_CFG_UUID16)) != 0) return 0;
    static const uint8_t notify_on[2] = {1, 0};
    ble_gattc_write_flat(h, dsc->handle, notify_on, sizeof(notify_on), cccd_written, NULL);
    return BLE_HS_EDONE; // First CCCD after FFE1's value handle is FFE1's.
}

static int chr_found(uint16_t h, const struct ble_gatt_error *error, const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (error->status == 0) {
        ffe1_handle = chr->val_handle;
    } else if (error->status == BLE_HS_EDONE) {
        if (ffe1_handle == 0) {
            ESP_LOGE(TAG, "FFE1 not found; disconnecting");
            ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM);
        } else {
            ble_gattc_disc_all_dscs(h, ffe1_handle, 0xffff, dsc_found, NULL);
        }
    }
    return 0;
}

static bool is_our_scale(const struct ble_gap_disc_desc *disc, char *name, size_t name_size)
{
    name[0] = 0;
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, disc->data, disc->length_data) == 0 && fields.name != NULL) {
        size_t n = fields.name_len < name_size - 1 ? fields.name_len : name_size - 1;
        memcpy(name, fields.name, n);
        name[n] = 0;
    }
    if (has_remembered) return ble_addr_cmp(&disc->addr, &remembered) == 0;
    return strcasestr(name, "felicita") != NULL;
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            ESP_LOGW(TAG, "Connect failed: %d; rescanning", event->connect.status);
            start_scan();
            return 0;
        }
        conn = event->connect.conn_handle;
        ffe1_handle = 0;
        portENTER_CRITICAL(&lock);
        last_frame_us = esp_timer_get_time(); // starts the no-data watchdog in scale_status()
        portEXIT_CRITICAL(&lock);
        ++connects;
        ESP_LOGI(TAG, "Connected (#%u); discovering FFE1", connects);
        ble_gattc_disc_chrs_by_uuid(conn, 1, 0xffff, BLE_UUID16_DECLARE(0xFFE1), chr_found, NULL);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGW(TAG, "Disconnected: reason 0x%x after %u frames; rescanning",
                 event->disconnect.reason, frames);
        conn = BLE_HS_CONN_HANDLE_NONE;
        subscribed = false;
        portENTER_CRITICAL(&lock);
        flow_reset(&flow);
        tare_pending = false;
        portEXIT_CRITICAL(&lock);
        start_scan();
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        uint8_t d[32];
        uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
        if (len > sizeof(d)) len = sizeof(d);
        os_mbuf_copydata(event->notify_rx.om, 0, len, d);
        on_frame(d, len);
        return 0;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        ESP_LOGW(TAG, "Scan ended (reason %d)", event->disc_complete.reason);
        // We clear `scanning` before our own cancel, so this is an unexpected end: keep looking.
        if (scanning && conn == BLE_HS_CONN_HANDLE_NONE) start_scan();
        else scanning = false;
        return 0;
    case BLE_GAP_EVENT_DISC:
        break;
    default:
        return 0;
    }

    char name[32];
    if (!is_our_scale(&event->disc, name, sizeof(name))) {
        portENTER_CRITICAL(&lock);
        ++other_reports;
        portEXIT_CRITICAL(&lock);
        return 0;
    }

    char addr[18];
    addr_to_str(&event->disc.addr, addr);
    int64_t now = esp_timer_get_time();
    bool log_now;
    portENTER_CRITICAL(&lock);
    if (name[0]) strlcpy(felicita_name, name, sizeof(felicita_name));
    felicita_rssi = event->disc.rssi;
    felicita_seen_us = now;
    log_now = now - felicita_logged_us > 5000000;
    if (log_now) felicita_logged_us = now;
    portEXIT_CRITICAL(&lock);
    if (log_now) {
        ESP_LOGI(TAG, "Scale advertising: name='%s' addr=%s type=%u rssi=%d dBm",
                 name, addr, event->disc.addr.type, event->disc.rssi);
    }
    if (conn == BLE_HS_CONN_HANDLE_NONE && scanning) {
        ble_gap_disc_cancel();
        scanning = false;
        ble_addr_t peer = event->disc.addr;
        int rc = ble_gap_connect(own_addr_type, &peer, 10000, NULL, gap_event, NULL);
        ESP_LOGI(TAG, "Connecting to %s: rc=%d", addr, rc);
        if (rc != 0) start_scan();
    }
    return 0;
}

static void start_scan(void)
{
    if (idle) return; // scale_set_idle(false) restarts it
    if (ble_hs_id_infer_auto(0, &own_addr_type) != 0) {
        ESP_LOGE(TAG, "No usable BLE address");
        return;
    }
    // Active scan: names are often only in the scan response.
    struct ble_gap_disc_params params = {0};
    params.passive = 0;
    params.filter_duplicates = 0; // Keep RSSI updates flowing.
    int rc = ble_gap_disc(own_addr_type, BLE_HS_FOREVER, &params, gap_event, NULL);
    scanning = rc == 0 || rc == BLE_HS_EALREADY;
    if (scanning) ESP_LOGI(TAG, "Scanning for %s", has_remembered ? "remembered scale" : "any Felicita");
    else ESP_LOGE(TAG, "Scan start failed: %d", rc);
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE host reset: %d", reason);
    scanning = false;
    conn = BLE_HS_CONN_HANDLE_NONE;
    subscribed = false;
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t scale_start(void)
{
    load_remembered();
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE init failed: %s", esp_err_to_name(err));
        return err;
    }
    ble_hs_cfg.sync_cb = start_scan;
    ble_hs_cfg.reset_cb = on_reset;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

void scale_forget(void)
{
    nvs_handle_t nvs;
    if (nvs_open("scale", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_erase_key(nvs, "addr");
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    has_remembered = false; // the scan now takes the first Felicita it finds
    uint16_t h = conn;
    if (h != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM); // -> rescan
    ESP_LOGI(TAG, "Scale forgotten; looking for any Felicita");
}

void scale_set_idle(bool on)
{
    if (on == idle) return;
    idle = on;
    if (on && scanning) {
        scanning = false; // before the cancel, so DISC_COMPLETE doesn't rescan
        ble_gap_disc_cancel();
        ESP_LOGI(TAG, "Scan paused while the screen is off");
    } else if (!on && conn == BLE_HS_CONN_HANDLE_NONE && !scanning) {
        start_scan();
    }
}

esp_err_t scale_tare(void)
{
    uint16_t h = conn;
    if (h == BLE_HS_CONN_HANDLE_NONE || !subscribed) return ESP_ERR_INVALID_STATE;
    portENTER_CRITICAL(&lock);
    tare_pending = true;
    portEXIT_CRITICAL(&lock);
    uint8_t tare[8];
    size_t n = scale_proto_tare(SCALE_PROTO_FELICITA, tare, sizeof tare);
    if (!n) return ESP_ERR_NOT_SUPPORTED;
    int rc = ble_gattc_write_flat(h, ffe1_handle, tare, n, NULL, NULL);
    ESP_LOGI(TAG, "Tare sent: rc=%d", rc);
    return rc == 0 ? ESP_OK : ESP_FAIL;
}

void scale_get(scale_state_t *out)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    out->connected = conn != BLE_HS_CONN_HANDLE_NONE;
    out->live = out->connected && subscribed && now - last_frame_us < 2000000;
    out->grams = centigrams / 100.0f;
    out->smoothed = flow_smoothed(&flow);
    out->flow_gps = flow.flow_gps;
    out->stable = flow.stable;
    out->battery = battery;
    out->remembered = has_remembered;
    portEXIT_CRITICAL(&lock);
}

// Called every ~5 s from app_main; also logs the notification rate.
void scale_status(char *out, size_t size)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    int64_t age_s = (now - felicita_seen_us) / 1000000;
    bool seen = felicita_seen_us != 0;
    char name[32];
    strlcpy(name, felicita_name, sizeof(name));
    int rssi = felicita_rssi;
    unsigned others = other_reports;
    unsigned new_frames = frames - frames_reported;
    frames_reported = frames;
    int cg = centigrams;
    char u[3];
    strlcpy(u, unit, sizeof(u));
    int64_t quiet_us = now - last_frame_us;
    portEXIT_CRITICAL(&lock);
    float hz = rate_since_us ? new_frames * 1e6f / (now - rate_since_us) : 0;
    rate_since_us = now;

    // Connected but no data (subscribe failed, or the stream went quiet): the link alone
    // never recovers, so drop it; the disconnect handler rescans. The Felicita streams ~14 Hz.
    uint16_t h = conn;
    if (h != BLE_HS_CONN_HANDLE_NONE && quiet_us > SCALE_QUIET_US) {
        int rc = ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM);
        ESP_LOGW(TAG, "No data for %llds while connected; dropping link: rc=%d", (long long)(quiet_us / 1000000), rc);
    }

    // A scan that failed to start has no event to restart it.
    if (conn == BLE_HS_CONN_HANDLE_NONE && !scanning && !idle && ble_hs_synced() && !ble_gap_conn_active()) start_scan();

    if (conn != BLE_HS_CONN_HANDLE_NONE) {
        if (subscribed) ESP_LOGI(TAG, "Weight %s%d.%02d %s, %.1f frames/s",
                                cg < 0 ? "-" : "", abs(cg) / 100, abs(cg % 100), u, hz);
        snprintf(out, size, "BLE: %s %s%d.%02d %s %.1f Hz", subscribed ? "live" : "linking",
                 cg < 0 ? "-" : "", abs(cg) / 100, abs(cg % 100), u, hz);
    } else if (!scanning && !seen) snprintf(out, size, "BLE: not scanning");
    else if (!seen) snprintf(out, size, "BLE: scanning... (%u other adverts)", others);
    else if (age_s > 10) snprintf(out, size, "BLE: %s lost (%llds ago)", name, (long long)age_s);
    else snprintf(out, size, "BLE: %s %d dBm", name, rssi); // Address is in the serial log.
}
