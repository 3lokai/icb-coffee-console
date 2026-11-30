// Host check for main/flow.c:
//   cc -std=c11 -Imain test/flow_test.c main/flow.c -lm -o /tmp/flow_test && /tmp/flow_test
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "flow.h"

int main(void)
{
    flow_t f;
    flow_reset(&f);
    // Idle at 0 g, 14 Hz, ±0.03 g jitter: stable, no flow.
    int64_t t = 0;
    for (int i = 0; i < 28; ++i, t += 71) flow_add(&f, t, (i % 2) ? 0.03f : -0.03f);
    assert(f.stable);
    assert(fabsf(f.flow_gps) < 0.1f);

    // Pour at 5 g/s for 10 s: flow converges to ~5, not stable.
    float g = 0;
    for (int i = 0; i < 140; ++i, t += 71) flow_add(&f, t, g += 5.0f * 0.071f);
    assert(!f.stable);
    assert(fabsf(f.flow_gps - 5.0f) < 0.3f);

    // Stop pouring: flow decays to ~0 and weight becomes stable again within ~2 s.
    for (int i = 0; i < 28; ++i, t += 71) flow_add(&f, t, g);
    assert(f.stable);
    assert(fabsf(f.flow_gps) < 0.2f);
    assert(fabsf(flow_smoothed(&f) - g) < 0.05f);

    // A single sample has no window yet.
    flow_reset(&f);
    flow_add(&f, 0, 10);
    assert(!f.stable && f.flow_gps == 0);

    puts("flow_test OK");
    return 0;
}
