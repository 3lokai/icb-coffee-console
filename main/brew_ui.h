#pragma once
#include "lvgl.h"

// Recipe list and brew screens; adds a Brew button to home. Call with the display lock held.
void brew_ui_build(lv_obj_t *home);
// True from recipe pick until the brew is done or cancelled (dose step included).
bool brew_ui_busy(void);
// A finished brew not yet saved or discarded (or saving): no restart may lose it.
bool brew_ui_unsaved(void);
// Settings > My brewers (button on the settings screen, next to Display).
void brew_ui_build_settings(lv_obj_t *settings);
