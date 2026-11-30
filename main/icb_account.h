#pragma once
#include "lvgl.h"
// Account screen accessible from Connections. Starts worker after NVS and Wi-Fi initialization.
void icb_account_build(lv_obj_t *connections);
void icb_account_start(void);
