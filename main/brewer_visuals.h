#pragma once
#include "lvgl.h"

// Brewer subtitles and pictures. A brewer's picture is ASSET_DIR/brewers/<slug>.bin, where the
// slug is the name in lower case with spaces as '-' ("Hario Switch" -> hario-switch), so a
// brewer that only appears in a recipe file can have a picture too. Pictures may be missing.
typedef struct {
    const char *name;
    const char *subtitle;        // "" for brewers the firmware doesn't know
    const lv_image_dsc_t *image; // NULL when the card or file is missing
    bool hidden;                 // the user doesn't own it: Settings > My brewers
} brewer_visual_t;

const brewer_visual_t *brewer_visual(const char *name);
// After recipes_load(), before the brew screens are built.
void brewer_visuals_load(void);
// Owned brewers (Settings > My brewers), saved in NVS as the list of hidden ones, so a brewer
// that a new recipe file brings in shows up until the user hides it.
void brewer_owned_load(void); // after nvs_flash_init
bool brewer_owned(const char *name);
void brewer_set_owned(const char *name, bool owned);
// The brewer's picture scaled to fit size x size, or NULL when there is none.
lv_obj_t *brewer_picture(lv_obj_t *parent, const char *brewer, int size);
