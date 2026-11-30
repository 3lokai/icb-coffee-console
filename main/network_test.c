#include "network_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "clock.h"
#include "nvs_flash.h"

#define CONNECTED_BIT BIT0
#define TIME_BIT BIT1
#define FAILED_BIT BIT2

static const char *TAG = "network_test";
static EventGroupHandle_t events;
static esp_netif_t *station;
static bool credentials_present;
static unsigned retries;
static bool sntp_started;
static volatile bool scan_done;
static esp_err_t startup_result = ESP_ERR_INVALID_STATE;

static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (credentials_present) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        scan_done = true;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events, CONNECTED_BIT);
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGW(TAG, "Disconnected; reason %u", event->reason);
        if (!credentials_present) {
            // nothing to join yet: Settings > Connections
        } else if (retries++ < 5) {
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(events, FAILED_BIT);
            ESP_LOGW(TAG, "Connection retries exhausted; reboot to retry");
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retries = 0;
        xEventGroupClearBits(events, FAILED_BIT);
        xEventGroupSetBits(events, CONNECTED_BIT);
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
    credentials_present = saved.sta.ssid[0] != '\0';
    memset(&saved, 0, sizeof(saved));
    if (!credentials_present) ESP_LOGW(TAG, "No saved Wi-Fi network; choose one in Settings > Connections");
    else ESP_LOGI(TAG, "Saved Wi-Fi credentials found; attempting connection");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, network_event, NULL), TAG, "Wi-Fi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, network_event, NULL), TAG, "IP handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, network_event, NULL), TAG, "time handler");
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp.start = false;
    ESP_RETURN_ON_ERROR(esp_netif_sntp_init(&sntp), TAG, "SNTP init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "station mode");
    return esp_wifi_start();
}

esp_err_t network_test_start(void)
{
    startup_result = start_saved_network();
    return startup_result;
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
        snprintf(wifi, wifi_size, "Wi-Fi: %s", state & FAILED_BIT ? "connection failed" : "connecting...");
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
    scan_done = false;
    return startup_result == ESP_OK ? esp_wifi_scan_start(NULL, false) : startup_result;
}

int network_scan_results(wifi_ap_record_t *out, int max)
{
    if (!scan_done) return -1;
    uint16_t n = max;
    if (esp_wifi_scan_get_ap_records(&n, out) != ESP_OK) n = 0;
    scan_done = false;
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
    esp_wifi_disconnect();
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c); // saved in NVS by the Wi-Fi driver
    memset(&c, 0, sizeof(c));
    if (err != ESP_OK) return err;
    credentials_present = true;
    retries = 0;
    xEventGroupClearBits(events, FAILED_BIT);
    ESP_LOGI(TAG, "Joining a new Wi-Fi network");
    esp_wifi_connect(); // may report "already connecting" after the disconnect event: fine
    return ESP_OK;
}
