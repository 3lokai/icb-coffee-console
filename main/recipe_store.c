#include "recipe_store.h"

#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "assets.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "recipe_json.h"

#define RECIPES_MAX 64
#define RECIPE_FILE_MAX 8192

static const char *TAG = "recipes";
static recipe_t *list; // PSRAM: ~1.5 KB each
static int count;

static void add(const recipe_t *r, const char *source)
{
    for (int i = 0; i < count; ++i) {
        if (!strcmp(list[i].brewer, r->brewer) && !strcmp(list[i].name, r->name)) {
            list[i] = *r;
            ESP_LOGI(TAG, "%s / %s from %s replaces the earlier one", r->brewer, r->name, source);
            return;
        }
    }
    if (count == RECIPES_MAX) {
        ESP_LOGW(TAG, "Skipping %s: already %d recipes", source, RECIPES_MAX);
        return;
    }
    list[count++] = *r;
}

static void load_file(const char *path, char *buf, recipe_t *r)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return;
    size_t n = fread(buf, 1, RECIPE_FILE_MAX, f);
    bool too_big = fgetc(f) != EOF;
    bool read_failed = ferror(f);
    fclose(f);
    if (read_failed) {
        ESP_LOGW(TAG, "Skipping %s: SD read error", path);
        return;
    }
    if (too_big) {
        ESP_LOGW(TAG, "Skipping %s: larger than %d bytes", path, RECIPE_FILE_MAX);
        return;
    }
    buf[n] = 0;
    const char *err = recipe_from_json(buf, r);
    if (err == NULL) err = recipe_validate(r);
    if (err) {
        ESP_LOGW(TAG, "Skipping %s: %s", path, err);
        return;
    }
    add(r, path);
}

void recipes_load(void)
{
    list = heap_caps_calloc(RECIPES_MAX, sizeof(*list), MALLOC_CAP_SPIRAM);
    assert(list);
    for (int i = 0; i < bundled_recipe_count; ++i) {
        const char *err = recipe_validate(&bundled_recipes[i]);
        if (err) ESP_LOGE(TAG, "Invalid bundled recipe: %s", err);
        else add(&bundled_recipes[i], "firmware");
    }

    DIR *dir = opendir(ASSET_DIR "/recipes");
    if (dir == NULL) return; // no card or no folder: bundled recipes only
    char *buf = malloc(RECIPE_FILE_MAX + 1);
    recipe_t *r = malloc(sizeof(*r));
    char path[300];
    for (struct dirent *e; buf && r && (e = readdir(dir)) != NULL;) {
        size_t len = strlen(e->d_name);
        if (len < 6 || strcasecmp(e->d_name + len - 5, ".json")) continue;
        snprintf(path, sizeof(path), ASSET_DIR "/recipes/%s", e->d_name);
        load_file(path, buf, r);
    }
    closedir(dir);
    free(buf);
    free(r);
    ESP_LOGI(TAG, "%d recipes (%d bundled)", count, bundled_recipe_count);
}

int recipes_count(void) { return count; }

const recipe_t *recipes_get(int i) { return i >= 0 && i < count ? &list[i] : NULL; }
