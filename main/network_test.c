#include "network_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "clock.h"
#include "nvs_flash.h"

#define CONNECTED_BIT BIT0
#define TIME_BIT BIT1
#define FAILED_BIT BIT2
#define FAST_RETRIES 5
#define RETRY_US 20000000 // not online this long after an attempt: try again, or the next known network
#define KNOWN_MAX 4

typedef struct { char ssid[33], pass[65]; } known_net_t;

static const char *TAG = "network_test";
static EventGroupHandle_t events;
static esp_netif_t *station;
static bool credentials_present;
static unsigned retries;
static bool sntp_started;
static volatile bool scan_done;
static volatile bool hold; // no automatic reconnects: the driver refuses to scan or change network while connecting
static esp_err_t startup_result = ESP_ERR_INVALID_STATE;

ESP_EVENT_DEFINE_BASE(RETRY_EVENT); // the retry timer's work runs in the event task, like everything else here
static esp_timer_handle_t retry_timer;
static bool associated, no_address; // joined the network; joined but never got an IP address
static uint8_t fail_reason;
static known_net_t known[KNOWN_MAX]; // networks that worked, most recent first (NVS, like the driver's own copy)
static int known_count, known_index = -1; // -1: trying a network that isn't in the list

static void retry_fired(void *arg)
{
    (void)arg;
    esp_event_post(RETRY_EVENT, 0, NULL, 0, 0);
}

static void arm_retry(void)
{
    esp_timer_stop(retry_timer);
    esp_timer_start_once(retry_timer, RETRY_US);
}

static void connect_now(void)
{
    esp_wifi_connect();
    arm_retry(); // until there's an address, something always tries again
}

static void resume_connecting(void)
{
    hold = false;
    if (!credentials_present || (xEventGroupGetBits(events) & CONNECTED_BIT)) return;
    retries = 0;
    xEventGroupClearBits(events, FAILED_BIT);
    connect_now();
}

static void load_known(void)
{
    nvs_handle_t nvs;
    size_t len = sizeof(known);
    if (nvs_open("networks", NVS_READONLY, &nvs) != ESP_OK) return;
    if (nvs_get_blob(nvs, "known", known, &len) == ESP_OK && len == sizeof(known)) {
        while (known_count < KNOWN_MAX && known[known_count].ssid[0]) ++known_count;
    }
    nvs_close(nvs);
}

// In RAM only: the driver's saved network stays the last one chosen in Settings, and flash isn't worn by retries.
static esp_err_t use_known(int i)
{
    wifi_config_t c = {0};
    memcpy(c.sta.ssid, known[i].ssid, sizeof(c.sta.ssid));
    memcpy(c.sta.password, known[i].pass, sizeof(c.sta.password));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c);
    memset(&c, 0, sizeof(c));
    if (err == ESP_OK) known_index = i;
    return err;
}

// This network gave us an address: put it first in the list.
static void remember_current(void)
{
    wifi_config_t c = {0};
    if (esp_wifi_get_config(WIFI_IF_STA, &c) != ESP_OK) return;
    known_net_t now = {0};
    memcpy(now.ssid, c.sta.ssid, sizeof(c.sta.ssid));
    memcpy(now.pass, c.sta.password, sizeof(c.sta.password));
    memset(&c, 0, sizeof(c));
    known_index = 0;
    if (!known_count || memcmp(&known[0], &now, sizeof(now))) {
        int at = 0;
        while (at < known_count && strcmp(known[at].ssid, now.ssid)) ++at;
        if (at == known_count) {
            if (known_count < KNOWN_MAX) ++known_count;
            else --at; // full: the oldest goes
        }
        memmove(&known[1], &known[0], at * sizeof(known[0]));
        known[0] = now;
        nvs_handle_t nvs;
        if (nvs_open("networks", NVS_READWRITE, &nvs) == ESP_OK) {
            esp_err_t err = nvs_set_blob(nvs, "known", known, sizeof(known));
            if (err == ESP_OK) err = nvs_commit(nvs);
            if (err != ESP_OK) ESP_LOGW(TAG, "Known networks not saved: %s", esp_err_to_name(err));
            nvs_close(nvs);
        }
    }
    memset(&now, 0, sizeof(now));
}

static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (credentials_present) connect_now();
    } else if (base == RETRY_EVENT) {
        if (hold || !credentials_present || (xEventGroupGetBits(events) & CONNECTED_BIT)) return;
        if (associated) { // joined, but the router never gave an address
            no_address = true;
            retries = FAST_RETRIES;
            esp_wifi_disconnect();
            arm_retry();
            return;
        }
        if (known_count) use_known((known_index + 1) % known_count);
        connect_now();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        associated = true;
        no_address = false;
        arm_retry(); // limit on waiting for an address
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        scan_done = true;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events, CONNECTED_BIT);
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGW(TAG, "Disconnected; reason %u", event->reason);
        fail_reason = event->reason;
        if (!associated) no_address = false;
        associated = false;
        if (!credentials_present || hold) {
            // nothing to join yet (Settings > Connections), or a scan or join is under way
        } else if (retries < FAST_RETRIES) {
            ++retries;
            connect_now();
        } else {
            xEventGroupSetBits(events, FAILED_BIT);
            arm_retry();
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        if (!associated) return;
        xEventGroupClearBits(events, CONNECTED_BIT);
        arm_retry();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retries = 0;
        esp_timer_stop(retry_timer);
        xEventGroupClearBits(events, FAILED_BIT);
        xEventGroupSetBits(events, CONNECTED_BIT);
        remember_current();
        const ip_event_got_ip_t *event = data;
        ESP_LOGI(TAG, "Wi-Fi IP: " IPSTR, IP2STR(&event->ip_info.ip));
        if (!sntp_started) {
            esp_err_t err = esp_netif_sntp_start();
            sntp_started = err == ESP_OK;
            ESP_LOGI(TAG, "SNTP start: %s", esp_err_to_name(err));
        }
    } else if (base == NETIF_SNTP_EVENT && id == NETIF_SNTP_TIME_SYNC) {
        xEventGroupSetBits(events, TIME_BIT);
        ESP_LOGI(TAG, "NTP synchronization confirmed");
        clock_save(); // so the clock is right after a restart without Wi-Fi
    }
}

static esp_err_t start_saved_network(void)
{
    // Never erase NVS to recover initialization failures: it may hold factory data.
    ESP_RETURN_ON_ERROR(nvs_flash_init(), TAG, "NVS init failed; contents preserved");
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif init");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "event loop");
    events = xEventGroupCreate();
    ESP_RETURN_ON_FALSE(events, ESP_ERR_NO_MEM, TAG, "event group");
    station = esp_netif_create_default_wifi_sta();
    ESP_RETURN_ON_FALSE(station, ESP_ERR_NO_MEM, TAG, "station netif");
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), TAG, "Wi-Fi init");
    // Inspect the SDK's saved station config without printing SSID or password.
    wifi_config_t saved = {0};
    ESP_RETURN_ON_ERROR(esp_wifi_get_config(WIFI_IF_STA, &saved), TAG, "saved station config");
    load_known();
    credentials_present = saved.sta.ssid[0] != '\0' || known_count;
    memset(&saved, 0, sizeof(saved));
    if (!credentials_present) ESP_LOGW(TAG, "No saved Wi-Fi network; choose one in Settings > Connections");
    else ESP_LOGI(TAG, "Saved Wi-Fi credentials found; attempting connection");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, network_event, NULL), TAG, "Wi-Fi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, network_event, NULL), TAG, "IP handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, network_event, NULL), TAG, "lost IP handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(RETRY_EVENT, ESP_EVENT_ANY_ID, network_event, NULL), TAG, "retry handler");
    const esp_timer_create_args_t timer = {.callback = retry_fired, .name = "wifi_retry"};
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer, &retry_timer), TAG, "retry timer");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, network_event, NULL), TAG, "time handler");
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp.start = false;
    ESP_RETURN_ON_ERROR(esp_netif_sntp_init(&sntp), TAG, "SNTP init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "station mode");
    if (known_count) use_known(0); // the last one that worked; on failure the driver's own saved network stands
    return esp_wifi_start();
}

esp_err_t network_test_start(void)
{
    startup_result = start_saved_network();
    return startup_result;
}

static void failure_text(char *out, size_t size)
{
    if (no_address) {
        snprintf(out, size, "Wi-Fi: joined, but the router gave no address");
        return;
    }
    switch (fail_reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        snprintf(out, size, "Wi-Fi: network not found");
        break;
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        snprintf(out, size, "Wi-Fi: security type not supported");
        break;
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL:
        snprintf(out, size, "Wi-Fi: could not join; check the password");
        break;
    default:
        snprintf(out, size, "Wi-Fi: connection failed (reason %u)", fail_reason);
    }
}

void network_test_status(char *wifi, size_t wifi_size, char *clock, size_t clock_size)
{
    EventBits_t state = events ? xEventGroupGetBits(events) : 0;
    if (startup_result != ESP_OK) {
        snprintf(wifi, wifi_size, "Wi-Fi: %s", esp_err_to_name(startup_result));
    } else if (!credentials_present) {
        snprintf(wifi, wifi_size, "Wi-Fi: no network chosen");
    } else if (state & CONNECTED_BIT) {
        wifi_ap_record_t ap;
        esp_netif_ip_info_t ip;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && esp_netif_get_ip_info(station, &ip) == ESP_OK) {
            snprintf(wifi, wifi_size, "Wi-Fi: " IPSTR "  RSSI %d dBm", IP2STR(&ip.ip), ap.rssi);
        } else {
            snprintf(wifi, wifi_size, "Wi-Fi: link changing");
        }
    } else {
        if (state & FAILED_BIT) failure_text(wifi, wifi_size);
        else snprintf(wifi, wifi_size, "Wi-Fi: connecting...");
    }
    if (state & TIME_BIT) {
        time_t now = time(NULL);
        struct tm local;
        localtime_r(&now, &local);
        strftime(clock, clock_size, "Time: %Y-%m-%d %H:%M:%S IST", &local);
    } else if (clock_valid()) {
        time_t now = time(NULL);
        struct tm local;
        localtime_r(&now, &local);
        strftime(clock, clock_size, "Time: %Y-%m-%d %H:%M:%S IST (board clock)", &local);
    } else {
        snprintf(clock, clock_size, "Time: waiting for NTP");
    }
}

esp_err_t network_scan_start(void)
{
    if (startup_result != ESP_OK) return startup_result;
    if (hold) return ESP_OK; // already scanning; its results are on the way
    hold = true;
    scan_done = false;
    if (!(xEventGroupGetBits(events) & CONNECTED_BIT)) esp_wifi_disconnect(); // stop trying the saved network
    esp_err_t err = esp_wifi_scan_start(NULL, false);
    for (int i = 0; err == ESP_ERR_WIFI_STATE && i < 10; ++i) { // the disconnect takes a moment
        vTaskDelay(pdMS_TO_TICKS(50));
        err = esp_wifi_scan_start(NULL, false);
    }
    if (err != ESP_OK) resume_connecting();
    return err;
}

int network_scan_results(wifi_ap_record_t *out, int max)
{
    if (!scan_done) return -1;
    uint16_t n = max;
    if (esp_wifi_scan_get_ap_records(&n, out) != ESP_OK) n = 0;
    scan_done = false;
    resume_connecting(); // only now: connecting scans too and would replace the results
    return n;
}

bool network_ssid(char *out, size_t size)
{
    wifi_config_t c = {0};
    bool ok = credentials_present && esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK;
    strlcpy(out, ok ? (const char *)c.sta.ssid : "", size);
    memset(&c, 0, sizeof(c)); // the password
    return ok;
}

esp_err_t network_join(const char *ssid, const char *password)
{
    if (startup_result != ESP_OK) return startup_result;
    wifi_config_t c = {0};
    strlcpy((char *)c.sta.ssid, ssid, sizeof(c.sta.ssid));
    strlcpy((char *)c.sta.password, password, sizeof(c.sta.password));
    hold = true;
    esp_wifi_disconnect();
    esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c); // saved in NVS by the Wi-Fi driver
    for (int i = 0; err == ESP_ERR_WIFI_STATE && i < 10; ++i) {
        vTaskDelay(pdMS_TO_TICKS(50));
        err = esp_wifi_set_config(WIFI_IF_STA, &c);
    }
    memset(&c, 0, sizeof(c));
    if (err != ESP_OK) {
        resume_connecting();
        return err;
    }
    credentials_present = true;
    known_index = -1;
    xEventGroupClearBits(events, CONNECTED_BIT); // its disconnect event may still be queued
    ESP_LOGI(TAG, "Joining a new Wi-Fi network");
    resume_connecting(); // may report "already connecting" after the disconnect event: fine
    return ESP_OK;
}
