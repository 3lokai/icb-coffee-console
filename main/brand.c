#include "brand.h"
#include <string.h>

#include "lvgl_private.h" // lv_theme_t is private in LVGL 9.4; extending a theme needs it

// A child of LVGL's default dark theme: the default theme handles every widget, and this
// recolours screens, buttons and sliders. Styles added later per object still win.
static lv_theme_t theme;
static lv_style_t screen, button, button_pressed, button_disabled, outline, outline_pressed, card,
    card_pressed, track, field, outline_disabled;

static void apply(lv_theme_t *th, lv_obj_t *obj)
{
    (void)th;
    if (lv_obj_get_parent(obj) == NULL) {
        lv_obj_add_style(obj, &screen, 0);
    } else if (lv_obj_check_type(obj, &lv_button_class)) {
        lv_obj_add_style(obj, &button, 0);
        lv_obj_add_style(obj, &button_pressed, LV_STATE_PRESSED);
        lv_obj_add_style(obj, &button_disabled, LV_STATE_DISABLED);
    } else if (lv_obj_check_type(obj, &lv_slider_class)) {
        lv_obj_add_style(obj, &track, 0);
    } else if (lv_obj_check_type(obj, &lv_textarea_class)) {
        lv_obj_add_style(obj, &field, 0);
    }
}

void brand_theme_apply(void)
{
    lv_display_t *d = lv_display_get_default();
    lv_theme_t *base = lv_theme_default_init(d, lv_color_hex(C_ACCENT), lv_color_hex(C_PRIMARY), true, &icb_small_20);

    lv_style_init(&screen);
    lv_style_set_bg_color(&screen, lv_color_hex(C_GROUND));
    lv_style_set_text_color(&screen, lv_color_hex(C_INK));

    lv_style_init(&button);
    lv_style_set_bg_color(&button, lv_color_hex(C_PRIMARY));
    lv_style_set_text_color(&button, lv_color_hex(C_ON_PRIMARY));
    lv_style_set_text_font(&button, &icb_ui_28);
    lv_style_set_radius(&button, 12);
    lv_style_set_shadow_width(&button, 0);
    lv_style_init(&button_pressed);
    lv_style_set_bg_color(&button_pressed, lv_color_hex(0xCDBDA6)); // primary, a step darker
    // The default theme greys disabled buttons; keep the brand colour, just faded.
    lv_style_init(&button_disabled);
    lv_style_set_bg_color(&button_disabled, lv_color_hex(C_PRIMARY));
    lv_style_set_text_color(&button_disabled, lv_color_hex(C_ON_PRIMARY));
    lv_style_set_opa(&button_disabled, LV_OPA_40);
    lv_style_init(&outline_disabled);
    lv_style_set_bg_opa(&outline_disabled, LV_OPA_TRANSP);
    lv_style_set_text_color(&outline_disabled, lv_color_hex(C_INK));

    lv_style_init(&outline);
    lv_style_set_bg_opa(&outline, LV_OPA_TRANSP);
    lv_style_set_border_width(&outline, 2);
    lv_style_set_border_color(&outline, lv_color_hex(C_HAIRLINE));
    lv_style_set_text_color(&outline, lv_color_hex(C_INK));
    lv_style_init(&outline_pressed);
    lv_style_set_bg_opa(&outline_pressed, LV_OPA_COVER);
    lv_style_set_bg_color(&outline_pressed, lv_color_hex(C_SURFACE));

    lv_style_init(&card);
    lv_style_set_bg_color(&card, lv_color_hex(C_SURFACE));
    lv_style_set_border_width(&card, 1);
    lv_style_set_border_color(&card, lv_color_hex(C_HAIRLINE));
    lv_style_set_text_color(&card, lv_color_hex(C_INK));
    lv_style_init(&card_pressed);
    lv_style_set_bg_color(&card_pressed, lv_color_hex(C_HAIRLINE));

    lv_style_init(&field); // text boxes: the default theme's are blue-grey
    lv_style_set_bg_color(&field, lv_color_hex(C_SURFACE));
    lv_style_set_bg_opa(&field, LV_OPA_COVER);
    lv_style_set_border_width(&field, 1);
    lv_style_set_border_color(&field, lv_color_hex(C_HAIRLINE));
    lv_style_set_text_color(&field, lv_color_hex(C_INK));
    lv_style_set_radius(&field, 12);

    lv_style_init(&track);
    lv_style_set_bg_color(&track, lv_color_hex(C_HAIRLINE));

    theme = *base;
    lv_theme_set_parent(&theme, base);
    lv_theme_set_apply_cb(&theme, apply);
    lv_display_set_theme(d, &theme);
}

void brand_outline(lv_obj_t *b)
{
    lv_obj_add_style(b, &outline, 0);
    lv_obj_add_style(b, &outline_pressed, LV_STATE_PRESSED);
    lv_obj_add_style(b, &outline_disabled, LV_STATE_DISABLED);
}

void brand_card(lv_obj_t *b)
{
    lv_obj_add_style(b, &card, 0);
    lv_obj_add_style(b, &card_pressed, LV_STATE_PRESSED);
}

// Text labels instead of LV_SYMBOL_*: the brand fonts are ASCII only, so lv_keyboard's keys
// would be blank.
static const char *const lower_map[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "Del", "\n",
                                        "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
                                        "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
                                        "ABC", "z", "x", "c", "v", "b", "n", "m", "#+=", "\n", "Space", ""};
static const char *const upper_map[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "Del", "\n",
                                        "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
                                        "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
                                        "abc", "Z", "X", "C", "V", "B", "N", "M", "#+=", "\n", "Space", ""};
static const char *const symbol_map[] = {"!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "Del", "\n",
                                         "-", "_", "=", "+", "[", "]", "{", "}", "\\", "|", "\n",
                                         ";", ":", "'", "\"", ",", ".", "<", ">", "/", "?", "\n",
                                         "abc", "`", "~", "\n", "Space", ""};

static void key_map(lv_obj_t *keys, const char *const *map)
{
    lv_buttonmatrix_set_map(keys, map);
    for (uint32_t i = 0, id = 0; map[i][0]; ++i) {
        if (!strcmp(map[i], "\n")) continue;
        if (strlen(map[i]) > 1 && strcmp(map[i], "Space")) lv_buttonmatrix_set_button_width(keys, id, 2);
        ++id;
    }
}

static void key_pressed(lv_event_t *e)
{
    lv_obj_t *keys = lv_event_get_target(e), *area = lv_event_get_user_data(e);
    const char *k = lv_buttonmatrix_get_button_text(keys, lv_buttonmatrix_get_selected_button(keys));
    if (k == NULL) return;
    if (!strcmp(k, "Del")) lv_textarea_delete_char(area);
    else if (!strcmp(k, "Space")) lv_textarea_add_char(area, ' ');
    else if (!strcmp(k, "ABC")) key_map(keys, upper_map);
    else if (!strcmp(k, "abc")) key_map(keys, lower_map);
    else if (!strcmp(k, "#+=")) key_map(keys, symbol_map);
    else lv_textarea_add_text(area, k);
}

lv_obj_t *brand_keyboard(lv_obj_t *parent, lv_obj_t *textarea, int height)
{
    lv_obj_t *keys = lv_buttonmatrix_create(parent);
    key_map(keys, lower_map);
    lv_obj_set_size(keys, 800, height);
    lv_obj_align(keys, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(keys, lv_color_hex(C_GROUND), 0);
    lv_obj_set_style_border_width(keys, 0, 0);
    lv_obj_set_style_pad_all(keys, 6, 0);
    lv_obj_set_style_pad_gap(keys, 6, 0);
    lv_obj_set_style_bg_color(keys, lv_color_hex(C_SURFACE), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, lv_color_hex(C_ACCENT), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_font(keys, &icb_ui_28, LV_PART_ITEMS);
    lv_obj_set_style_text_color(keys, lv_color_hex(C_INK), LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keys, 0, LV_PART_ITEMS);
    lv_obj_add_event_cb(keys, key_pressed, LV_EVENT_VALUE_CHANGED, textarea);
    return keys;
}
