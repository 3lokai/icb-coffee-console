#include "assets.h"

#include <stdio.h>
#include <stdlib.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lvgl_private.h" // lv_image_cache_drop: LVGL 9.4 keeps the image cache API private

static const char *TAG = "assets";

lv_image_dsc_t *asset_image_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL; // no card or no file: normal, the UI shows text alone
    lv_image_header_t h;
    uint8_t *data = NULL;
    lv_image_dsc_t *image = NULL;
    // The card is removable and user-writable: check the header before trusting sizes.
    if (fread(&h, sizeof(h), 1, f) != 1 || h.magic != LV_IMAGE_HEADER_MAGIC || h.flags != 0 ||
        (h.cf != LV_COLOR_FORMAT_RGB565 && h.cf != LV_COLOR_FORMAT_RGB565A8) || h.w == 0 || h.h == 0 ||
        h.w > 800 || h.h > 480 || h.stride != h.w * 2)
        goto bad;
    size_t size = (size_t)h.stride * h.h + (h.cf == LV_COLOR_FORMAT_RGB565A8 ? (size_t)h.w * h.h : 0);
    data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    image = calloc(1, sizeof(*image));
    if (data == NULL || image == NULL || fread(data, 1, size, f) != size || fgetc(f) != EOF) goto bad;
    fclose(f);
    image->header = h;
    image->data = data;
    image->data_size = size;
    return image;
bad:
    ESP_LOGW(TAG, "Skipping %s: not a %s", path, data && image ? "complete picture" : "valid RGB565 picture");
    fclose(f);
    free(data);
    free(image);
    return NULL;
}

void asset_image_free(lv_image_dsc_t *image)
{
    if (image == NULL) return;
    lv_image_cache_drop(image);
    free((void *)image->data);
    free(image);
}
