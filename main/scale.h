#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

typedef struct {
    bool connected;  // BLE link up
    bool live;       // subscribed and a frame arrived in the last 2 s
    float grams;     // latest raw reading
    float smoothed;  // Beanconqueror-style smoothed weight
    float flow_gps;
    bool stable;
    int battery;     // %, from byte 15
    bool remembered; // a scale address is stored in NVS
} scale_state_t;

esp_err_t scale_start(void); // Needs NVS initialised.
void scale_get(scale_state_t *out);
esp_err_t scale_tare(void);
// Screen off: stop looking for the scale (a live link is kept). false resumes the scan.
void scale_set_idle(bool idle);
void scale_forget(void); // Settings > Connections: drop the remembered scale, pair the next one
void scale_status(char *out, size_t size); // One-line diagnostics text; logs the rate.
