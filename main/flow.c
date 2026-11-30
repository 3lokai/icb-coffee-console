#include "flow.h"

#include <string.h>

void flow_reset(flow_t *f)
{
    memset(f, 0, sizeof(*f));
}

float flow_smoothed(const flow_t *f)
{
    return f->count ? f->smoothed[(f->head + FLOW_HISTORY - 1) % FLOW_HISTORY] : 0;
}

void flow_add(flow_t *f, int64_t t_ms, float grams)
{
    float s = f->count ? 0.3f * grams + 0.7f * flow_smoothed(f) : grams;
    f->t_ms[f->head] = t_ms;
    f->smoothed[f->head] = s;
    f->raw[f->head] = grams;
    f->head = (f->head + 1) % FLOW_HISTORY;
    if (f->count < FLOW_HISTORY) ++f->count;

    // Walk back to the oldest sample inside the window.
    float lo = grams, hi = grams;
    int oldest = -1;
    for (int k = 1; k < f->count; ++k) {
        int i = (f->head + FLOW_HISTORY - 1 - k) % FLOW_HISTORY;
        if (t_ms - f->t_ms[i] > FLOW_WINDOW_MS) break;
        oldest = i;
        if (f->raw[i] < lo) lo = f->raw[i];
        if (f->raw[i] > hi) hi = f->raw[i];
    }
    if (oldest < 0) {
        f->flow_gps = 0;
        f->stable = false;
        return;
    }
    int64_t dt = t_ms - f->t_ms[oldest];
    f->flow_gps = dt > 0 ? (s - f->smoothed[oldest]) * 1000.0f / dt : 0;
    // Stable needs a nearly full window, so one quiet sample after a pour doesn't count.
    f->stable = dt >= FLOW_WINDOW_MS * 3 / 4 && hi - lo <= FLOW_STABLE_G;
}
