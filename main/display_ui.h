#pragma once
#include "lvgl.h"

#define DISPLAY_BRIGHTNESS 70 // default awake backlight %; Settings > Brightness overrides it

// Screensaver clock, screen off, tap to wake, the Display settings panel (reached from
// settings), the Settings brightness/volume/screen rows and the battery indicator. Call with
// the display lock held.
void display_ui_build(lv_obj_t *settings, lv_obj_t *home);
// Saved screensaver choices from NVS; after nvs_flash_init, with the display lock held.
void display_ui_load_settings(void);
// Latest VBAT in mV (0 = no reading yet); safe from any task.
void display_ui_set_battery(int mv);
int display_ui_battery_mv(void);
// The 24-hour / 12-hour row, on another settings screen; before display_ui_load_settings().
void display_ui_build_clock_row(lv_obj_t *parent, int y);
bool display_ui_clock_12h(void);
