#pragma once
#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "lvgl.h"

// Pictures live on the SD card, not in the app: ASSET_DIR/brewers/*.bin and ASSET_DIR/saver/*.bin,
// made by scripts/make-sd-assets.py. Each file is LVGL's .bin layout (12-byte header, raw pixels).
#define ASSET_DIR BSP_SD_MOUNT_POINT "/coffee"

// Reads an RGB565 or RGB565A8 picture into PSRAM. NULL if it is missing or malformed; the UI then
// shows text alone, so a missing card never blocks brewing.
lv_image_dsc_t *asset_image_load(const char *path);
// Frees a loaded picture and drops it from LVGL's image cache. Call with the display lock held.
void asset_image_free(lv_image_dsc_t *image);
