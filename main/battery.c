#include "battery.h"

// Measured 2026-11-22: share of run time left at each smoothed voltage, full charge to
// shutdown (87 min, full brightness, screen always on, Wi-Fi up). Under that load a full
// cell reads ~3957 mV and the board cut out at ~3000 mV; on USB it reads ~4040 (100 %).
// The reading sits flat at ~3955 mV for the first ~18 % of the run, so voltage can't tell
// 100 % from 82 %: the whole plateau reads 100 % (a full cell read 85 % on the old cliff).
static const struct {
    int mv, pct;
} curve[] = {
    {3000, 0}, {3100, 4}, {3200, 10}, {3300, 18}, {3400, 26}, {3500, 40}, {3600, 55},
    {3700, 61}, {3750, 63}, {3800, 80}, {3940, 100},
};

int battery_percent(int mv)
{
    const int n = sizeof(curve) / sizeof(curve[0]);
    if (mv <= curve[0].mv) return 0;
    for (int i = 1; i < n; ++i) {
        if (mv <= curve[i].mv)
            return curve[i - 1].pct +
                   (mv - curve[i - 1].mv) * (curve[i].pct - curve[i - 1].pct) / (curve[i].mv - curve[i - 1].mv);
    }
    return 100;
}
