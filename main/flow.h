#pragma once
#include <stdbool.h>
#include <stdint.h>

// Weight smoothing, flow rate and stability from raw scale samples.
// Matches Beanconqueror (bluetoothDevice.ts, brew-brewing-graph.component.ts):
// smoothed = 0.3 * raw + 0.7 * smoothed; flow = smoothed slope over ~1 s.
// Pure C so it builds on the host: test/flow_test.c.

#define FLOW_HISTORY 32         // > samples per window at ~14 Hz
#define FLOW_WINDOW_MS 1000     // calibration knob: flow and stability window
#define FLOW_STABLE_G 0.2f      // calibration knob: max spread in the window to call it stable

typedef struct {
    int64_t t_ms[FLOW_HISTORY];
    float smoothed[FLOW_HISTORY];
    float raw[FLOW_HISTORY];
    int head, count;
    float flow_gps; // g/s, smoothed slope
    bool stable;
} flow_t;

void flow_reset(flow_t *f);
void flow_add(flow_t *f, int64_t t_ms, float grams);
float flow_smoothed(const flow_t *f);
