#pragma once

// Battery: 3.7 V Li-ion on J5, charged by the board's CS8501 at 580 mA (R45 = 1.2 k).
// VBAT reaches the board controller's ADC through a 20 k / 10 k divider; the BSP's
// bsp_get_custom_io_adc() returns VBAT in mV, capped at 4200. Charging state (CHRG/STDBY)
// only drives LEDs, so software can't see it. Pure C: test/battery_test.c.

// VBAT in mV -> 0..100 %.
int battery_percent(int mv);
