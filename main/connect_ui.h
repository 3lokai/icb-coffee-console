#pragma once
#include "lvgl.h"

// Settings > Connections: change the Wi-Fi network (scan, password keyboard), forget the
// remembered scale, 24/12-hour clock. Call with the display lock held, before
// display_ui_load_settings().
void connect_ui_build(lv_obj_t *settings);
