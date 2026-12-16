#pragma once
#include "ui_icons.h"
#include "ui_theme.h"
/* Shared native editorial construction. No service access or scheduling here.
 */
lv_obj_t *ed_box(lv_obj_t *, int, int, int, int);
lv_obj_t *ed_text(lv_obj_t *, const char *, ui_type_role_t, uint32_t, int, int, int, int);
lv_obj_t *ed_button(lv_obj_t *, const char *, int, int, int, int, lv_event_cb_t, void *);
lv_obj_t *ed_icon_button(lv_obj_t *, ui_icon_kind_t, int, int, lv_event_cb_t, void *);
lv_obj_t *ed_header(lv_obj_t *, const char *, lv_event_cb_t, lv_event_cb_t);
lv_obj_t *ed_wifi(lv_obj_t *, int, int, lv_event_cb_t);
void ed_connectivity(bool, lv_event_cb_t);
void ed_navigation(lv_event_cb_t);
void ed_page(lv_obj_t *);
void ed_center(lv_obj_t *);
/* Shared borderless structure and accessible interaction treatment. */
static inline void editorial_rule(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_EDITORIAL_RULE), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
}
static inline lv_obj_t *editorial_hit(lv_obj_t *parent, int x, int y, int w, int h,
                                      lv_event_cb_t action) {
    lv_obj_t *o = lv_button_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_PRESSED_SURFACE), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(o, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_style_outline_width(o, 1, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_color(o, lv_color_hex(UI_MINT), LV_STATE_FOCUS_KEY);
    if (action)
        lv_obj_add_event_cb(o, action, LV_EVENT_SHORT_CLICKED, NULL);
    return o;
}

ui_metric_t ed_metric(lv_obj_t *, int, int, int, int, const char *, const char *, const char *,
                      const char *, uint32_t, bool);

void ed_fit(lv_obj_t *);

void ed_identity(lv_obj_t *);

/* A native scroll target must accept touch; structural ed_box() does not. */
void ed_scrollable(lv_obj_t *);

/* Strong primary controls without changing the app-wide default button weight. */
void ed_button_emphasis(lv_obj_t *);

/* Literal-title variant for approved mixed-case overview headings. */
lv_obj_t *ed_header_exact(lv_obj_t *, const char *, lv_event_cb_t, lv_event_cb_t);

/* Fit text within its own box, preserving the requested hierarchy. */
void ed_fit_label(lv_obj_t *, ui_type_role_t);
/* Optical centering from rendered glyph ink metrics, independent of font size. */
void ed_optical_center(lv_obj_t *,const lv_font_t *,int);
