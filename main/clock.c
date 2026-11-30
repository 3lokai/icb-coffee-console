#include "clock.h"

#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "esp_log.h"

static const char *TAG = "clock";
static bool rtc_ok;

bool clock_valid(void)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    return t.tm_year + 1900 >= 2025; // a cleared RTC reads 1970
}

void clock_restore(void)
{
    setenv("TZ", "IST-5:30", 1); // the RTC holds local time
    tzset();
    rtc_ok = bsp_rtc_init() == ESP_OK;
    pcf85063a_datetime_t d;
    if (!rtc_ok || bsp_get_rtc_time_date(&d) != ESP_OK) {
        ESP_LOGW(TAG, "Board clock unavailable");
        return;
    }
    struct tm t = {.tm_year = d.year - 1900, .tm_mon = d.month - 1, .tm_mday = d.day,
                   .tm_hour = d.hour, .tm_min = d.min, .tm_sec = d.sec, .tm_isdst = -1};
    if (d.year < 2025 || d.month < 1 || d.month > 12 || d.day < 1 || d.day > 31 || d.hour > 23 || d.min > 59 ||
        d.sec > 59) {
        ESP_LOGW(TAG, "Board clock not set yet; waiting for NTP");
        return;
    }
    struct timeval tv = {.tv_sec = mktime(&t)};
    settimeofday(&tv, NULL);
    ESP_LOGI(TAG, "Time from the board clock: %04u-%02u-%02u %02u:%02u", d.year, d.month, d.day, d.hour, d.min);
}

void clock_save(void)
{
    if (!rtc_ok) return;
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    pcf85063a_datetime_t d = {.year = t.tm_year + 1900, .month = t.tm_mon + 1, .day = t.tm_mday, .dotw = t.tm_wday,
                              .hour = t.tm_hour, .min = t.tm_min, .sec = t.tm_sec};
    esp_err_t err = bsp_set_rtc_time_date(d);
    ESP_LOGI(TAG, "Board clock set from NTP: %s", esp_err_to_name(err));
}
