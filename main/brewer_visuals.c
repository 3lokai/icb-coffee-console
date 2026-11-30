#include "brewer_visuals.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "esp_log.h"
#include "nvs.h"
#include "recipe_store.h"

#define BREWERS_MAX 16

static brewer_visual_t visuals[BREWERS_MAX] = {
    {.name = "Hario Switch", .subtitle = "Hybrid"},
    {.name = "Hario Neo", .subtitle = "Percolation"},
    {.name = "AeroPress", .subtitle = "Pressure brew"},
    {.name = "Pulsar Mini", .subtitle = "No-bypass"},
    {.name = "French Press", .subtitle = "Immersion"},
    {.name = "Hario V60", .subtitle = "Percolation"},
    {.name = "Chemex", .subtitle = "Percolation"},
    {.name = "Kalita Wave", .subtitle = "Flat-bottom"},
};
static int count = 8;

const brewer_visual_t *brewer_visual(const char *name)
{
    for (int i = 0; i < count; ++i)
        if (!strcmp(name, visuals[i].name)) return &visuals[i];
    return NULL;
}

void brewer_visuals_load(void)
{
    for (int i = 0; i < recipes_count() && count < BREWERS_MAX; ++i) {
        const char *name = recipes_get(i)->brewer; // stable: the recipe list never changes after load
        if (!brewer_visual(name)) visuals[count++] = (brewer_visual_t){name, "", NULL, false};
    }
    char path[96];
    for (int i = 0; i < count; ++i) {
        int n = snprintf(path, sizeof(path), ASSET_DIR "/brewers/");
        for (const char *c = visuals[i].name; *c && n < (int)sizeof(path) - 5; ++c)
            path[n++] = isalnum((unsigned char)*c) ? tolower((unsigned char)*c) : '-';
        strcpy(path + n, ".bin");
        visuals[i].image = asset_image_load(path);
    }
}

void brewer_owned_load(void)
{
    nvs_handle_t nvs;
    if (nvs_open("brewers", NVS_READONLY, &nvs) != ESP_OK) return; // nothing saved yet: all shown
    char hidden[BREWERS_MAX * 33] = "";
    size_t size = sizeof(hidden);
    if (nvs_get_str(nvs, "hidden", hidden, &size) == ESP_OK) {
        for (char *name = strtok(hidden, "\n"); name; name = strtok(NULL, "\n"))
            for (int i = 0; i < count; ++i)
                if (!strcmp(name, visuals[i].name)) visuals[i].hidden = true;
    }
    nvs_close(nvs);
}

bool brewer_owned(const char *name)
{
    const brewer_visual_t *v = brewer_visual(name);
    return v == NULL || !v->hidden;
}

void brewer_set_owned(const char *name, bool owned)
{
    brewer_visual_t *v = (brewer_visual_t *)brewer_visual(name);
    if (v == NULL) return;
    v->hidden = !owned;
    char hidden[BREWERS_MAX * 33] = "";
    for (int i = 0; i < count; ++i) {
        if (!visuals[i].hidden) continue;
        strcat(hidden, visuals[i].name);
        strcat(hidden, "\n");
    }
    nvs_handle_t nvs;
    if (nvs_open("brewers", NVS_READWRITE, &nvs) != ESP_OK || nvs_set_str(nvs, "hidden", hidden) != ESP_OK ||
        nvs_commit(nvs) != ESP_OK)
        ESP_LOGE("brewers", "NVS write failed; brewer choice not saved");
    nvs_close(nvs);
}

lv_obj_t *brewer_picture(lv_obj_t *parent, const char *brewer, int size)
{
    const brewer_visual_t *v = brewer_visual(brewer);
    if (v == NULL || v->image == NULL) return NULL;
    lv_obj_t *im = lv_image_create(parent);
    lv_image_set_src(im, v->image);
    lv_obj_set_size(im, size, size);
    lv_image_set_inner_align(im, LV_IMAGE_ALIGN_CONTAIN);
    return im;
}
