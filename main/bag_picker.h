#pragma once
#include "lvgl.h"
// Optional bag choice at brew start (C-L05a). Works unlinked/offline: the list is then the SD cache or empty,
// and "No bag / generic coffee" is always offered. Call with the display lock held.
void bag_picker_build(void);
// Open the picker; back is reloaded on pick/Back and changed() runs after the selection is updated.
void bag_picker_open(lv_obj_t *back, void (*changed)(void));
// Selected platform bag id (36 chars) or "" for none. Never derived from a coffee id.
const char *bag_picker_id(void);
// Short label for buttons: bag name or "No bag".
const char *bag_picker_label(void);
// ICB knows how much is left in the selected bag, so a dose can come off it.
bool bag_picker_weighed(void);
void bag_picker_clear(void);
// Delete the SD cache (sign out, revoke, unlink). Safe from any task.
void bag_picker_wipe(void);
