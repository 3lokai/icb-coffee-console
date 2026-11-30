#pragma once
#include "lvgl.h"

#include "fonts/icb_fonts.h"

// ICB brand: Deep Roast dark palette and Gambetta/Ranade (icb-v2 DESIGN.md).
#define C_GROUND 0x1E1510   // page ground
#define C_SURFACE 0x2A1E17  // paper surface: cards, tiles
#define C_INK 0xF6EFE3
#define C_MUTED 0xBFAF9D
#define C_HAIRLINE 0x43342A
#define C_PRIMARY 0xEBDCC6  // filled actions
#define C_ON_PRIMARY 0x1E1510
#define C_ACCENT 0xE28D66   // terracotta: selection, warnings, focus

// Install the brand theme on the default display. Call before creating any object.
void brand_theme_apply(void);
// Button looks beyond the default filled primary: outline for back/navigation and
// secondary actions, card for selectable tiles.
void brand_outline(lv_obj_t *button);
void brand_card(lv_obj_t *button);
// On-screen keyboard (letters, digits, symbols) at the bottom of parent, typing into textarea.
lv_obj_t *brand_keyboard(lv_obj_t *parent, lv_obj_t *textarea, int height);
