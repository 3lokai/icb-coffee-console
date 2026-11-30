#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_wifi_types.h"

esp_err_t network_test_start(void);
void network_test_status(char *wifi, size_t wifi_size, char *clock, size_t clock_size);
// Settings > Connections. Scan without blocking; results are -1 until the scan is done.
esp_err_t network_scan_start(void);
int network_scan_results(wifi_ap_record_t *out, int max);
bool network_ssid(char *out, size_t size); // the saved network's name; false when none
esp_err_t network_join(const char *ssid, const char *password); // saves it and connects
