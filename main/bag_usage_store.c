#include "bag_usage.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

static SemaphoreHandle_t lock;
static bag_uses_t uses;
static char held[37]; // RAM only: after a restart a brew left on the end screen is sent

// The whole queue is one blob; its length gives the count.
static bool save(void)
{
    nvs_handle_t n;
    if (nvs_open("bag_usage", NVS_READWRITE, &n) != ESP_OK) return false;
    esp_err_t e = uses.count ? nvs_set_blob(n, "uses", uses.items, (size_t)uses.count * sizeof(uses.items[0])) : nvs_erase_key(n, "uses");
    if (e == ESP_ERR_NVS_NOT_FOUND) e = ESP_OK;
    if (e == ESP_OK) e = nvs_commit(n);
    nvs_close(n);
    if (e != ESP_OK) ESP_LOGE("bag_usage", "save: %s", esp_err_to_name(e));
    return e == ESP_OK;
}
void usage_store_start(void)
{
    lock = xSemaphoreCreateMutex();
    nvs_handle_t n;
    if (nvs_open("bag_usage", NVS_READONLY, &n) != ESP_OK) return;
    size_t len = sizeof(uses.items);
    if (nvs_get_blob(n, "uses", uses.items, &len) == ESP_OK && len % sizeof(uses.items[0]) == 0) uses.count = (int)(len / sizeof(uses.items[0]));
    nvs_close(n);
}
bool usage_store_put(const bag_use_t *u)
{
    if (!lock) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    snprintf(held, sizeof(held), "%s", u->event_id);
    bag_usage_add(&uses, u);
    bool ok = save();
    if (!ok) bag_usage_remove(&uses, u->event_id);
    xSemaphoreGive(lock);
    return ok;
}
void usage_store_drop(const char *event_id)
{
    if (!lock) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (bag_usage_remove(&uses, event_id)) save();
    xSemaphoreGive(lock);
}
void usage_store_release(void)
{
    if (!lock) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    held[0] = 0;
    xSemaphoreGive(lock);
}
bool usage_store_next(bag_use_t *out)
{
    if (!lock) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bag_use_t *u = bag_usage_next(&uses, held);
    if (u) *out = *u;
    xSemaphoreGive(lock);
    return u != NULL;
}
