#include "editorial_widgets.h"
#include "src/misc/lv_text_private.h"
#include "editorial_widget_fonts.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "weather_locked_art.h"
#include "weather_locked_fonts.h"
#include <ctype.h>
#include <string.h>
/* UI-thread registry: bounded by visible screens/modals, removed on delete. */
static lv_obj_t *wifi_images[12];
static bool associated;
static lv_event_cb_t settings_action, menu_action;
void ed_navigation(lv_event_cb_t menu) { menu_action = menu; }
static void menu_open(lv_event_t *e) {
    if (menu_action)
        menu_action(e);
}
static void wifi_delete(lv_event_t *e) {
    for (unsigned i = 0; i < 12; i++)
        if (wifi_images[i] == lv_event_get_target_obj(e))
            wifi_images[i] = NULL;
}
static void wifi_open(lv_event_t *e) {
    if (settings_action)
        settings_action(e);
}
void ed_connectivity(bool connected, lv_event_cb_t settings) {
    associated = connected;
    if (settings)
        settings_action = settings;
    for (unsigned i = 0; i < 12; i++)
        if (wifi_images[i])
            lv_obj_set_style_image_opa(wifi_images[i], connected ? LV_OPA_COVER : LV_OPA_40, 0);
}
void ed_page(lv_obj_t *p) {
    ui_theme_page(p);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(p, 0, 0);
    lv_obj_set_style_radius(p, 0, 0);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
}
lv_obj_t *ed_box(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    return o;
}
lv_obj_t *ed_text(lv_obj_t *p, const char *s, ui_type_role_t role, uint32_t color, int x, int y,
                  int w, int h) {
    lv_obj_t *o = ui_text(p, s, role, color, x, y, w, h);
    if (role == UI_TYPE_PAGE)
        lv_obj_set_style_text_font(o, &ed_heading_font, 0);
    if (role == UI_TYPE_SECTION)
        lv_obj_set_style_text_font(o, &ed_section_font, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE);
    return o;
}
void ed_center(lv_obj_t *o) { lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0); }
lv_obj_t *ed_button(lv_obj_t *p, const char *s, int x, int y, int w, int h, lv_event_cb_t cb,
                    void *data) {
    lv_obj_t *o = editorial_hit(p, x, y, w, h, NULL);
    lv_obj_t *t = ed_text(o, s, UI_TYPE_BODY, UI_TEXT, 0, 0, w, h);
    ed_center(t);
    lv_obj_set_height(t, LV_SIZE_CONTENT);
    lv_obj_center(t);
    if (cb)
        lv_obj_add_event_cb(o, cb, LV_EVENT_SHORT_CLICKED, data);
    return o;
}
lv_obj_t *ed_icon_button(lv_obj_t *p, ui_icon_kind_t kind, int x, int y, lv_event_cb_t cb,
                         void *data) {
    lv_obj_t *o = editorial_hit(p, x, y, 48, 48, NULL);
    ui_icon(o, kind, 10, 10, 28, UI_TEXT);
    if (cb)
        lv_obj_add_event_cb(o, cb, LV_EVENT_SHORT_CLICKED, data);
    return o;
}
lv_obj_t *ed_wifi(lv_obj_t *p, int x, int y, lv_event_cb_t cb) {
    lv_obj_t *b = editorial_hit(p, x, y, 48, 48, cb ? cb : wifi_open);
    lv_obj_t *i = lv_image_create(b);
    lv_image_set_src(i, &wx_art_wifi);
    lv_obj_center(i);
    lv_obj_clear_flag(i, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_style_image_opa(i, associated ? LV_OPA_COVER : LV_OPA_40, 0);
    for (unsigned n = 0; n < 12; n++)
        if (!wifi_images[n]) {
            wifi_images[n] = i;
            lv_obj_add_event_cb(i, wifi_delete, LV_EVENT_DELETE, NULL);
            break;
        }
    return i;
}
static lv_obj_t *header_impl(lv_obj_t *p, const char *title, lv_event_cb_t menu, lv_event_cb_t wifi,
                             bool uppercase) {
    lv_obj_t *b = editorial_hit(p, 12, 5, 58, 48, menu ? menu : menu_open);
    lv_obj_t *i = lv_image_create(b);
    lv_image_set_src(i, &wx_art_menu);
    lv_obj_center(i);
    lv_obj_clear_flag(i, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    editorial_rule(p, 80, 12, 1, 30);
    /* ASCII page-title policy only: labels/data/prose remain untouched. */
    lv_obj_t *heading = ed_text(p, title, UI_TYPE_PAGE, UI_TEXT, 94, 7, 650, 40);
    if (uppercase) {
        char *caps = lv_label_get_text(heading);
        for (char *c = caps; *c; c++)
            if ((unsigned char)*c < 128)
                *c = toupper((unsigned char)*c);
        lv_obj_invalidate(heading);
    }
    ui_text_fit(heading, UI_TYPE_PAGE);
    lv_obj_t *w = ed_wifi(p, 962, 5, wifi);
    editorial_rule(p, 22, 52, 980, 1);
    return w;
}

lv_obj_t *ed_header_exact(lv_obj_t *p, const char *title, lv_event_cb_t menu, lv_event_cb_t wifi) {
    return header_impl(p, title, menu, wifi, false);
}
lv_obj_t *ed_header(lv_obj_t *p, const char *title, lv_event_cb_t menu, lv_event_cb_t wifi) {
    return header_impl(p, title, menu, wifi, true);
}

ui_metric_t ed_metric(lv_obj_t *p, int x, int y, int w, int h, const char *caption,
                      const char *value, const char *unit, const char *note, uint32_t color,
                      bool below) {
    ui_metric_t m = {0};
    m.root = ed_box(p, x, y, w, h);
    m.caption = ed_text(m.root, caption ? caption : "", UI_TYPE_BODY, UI_MUTED, 0,
                        below ? h - 24 : 0, w, 26);
    ed_center(m.caption);
    int top = below ? 0 : 28,
        tail = (unit && unit[0] ? 23 : 0) + (note && note[0] ? 22 : 0) + (below ? 24 : 0);
    lv_obj_t *area = ed_box(m.root, 0, top, w, h - top - tail);
    ui_type_role_t role = h - top - tail >= 60   ? UI_TYPE_HERO
                          : h - top - tail >= 50 ? UI_TYPE_METRIC
                          : h - top - tail >= 40 ? UI_TYPE_PAGE
                          : h - top - tail >= 28 ? UI_TYPE_SECTION
                                                 : UI_TYPE_BODY;
    m.value = ed_text(area, value ? value : "--", role, color, 0, 0, w, h - top - tail);
    ed_fit(m.value);
    lv_obj_set_height(m.value, LV_SIZE_CONTENT);
    lv_obj_align(m.value, LV_ALIGN_CENTER, 0, 0);
    ed_center(m.value);
    int uy = h - tail + (below ? 0 : 0);
    m.unit = ed_text(m.root, unit ? unit : "", UI_TYPE_BODY, UI_MUTED, 0, uy, w, 23);
    ed_center(m.unit);
    m.note =
        ed_text(m.root, note ? note : "", UI_TYPE_SMALL, UI_MUTED, 0, h - (below ? 50 : 22), w, 22);
    ed_center(m.note);
    if (!unit || !unit[0])
        lv_obj_add_flag(m.unit, LV_OBJ_FLAG_HIDDEN);
    if (!note || !note[0])
        lv_obj_add_flag(m.note, LV_OBJ_FLAG_HIDDEN);
    if (!caption || !caption[0])
        lv_obj_add_flag(m.caption, LV_OBJ_FLAG_HIDDEN);
    return m;
}

void ed_fit(lv_obj_t *o) {
    const char *text = lv_label_get_text(o);
    bool numeric = true;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++)
        if (*p < 128 && !strchr("0123456789+-%/., ", *p))
            numeric = false;
    int h = lv_obj_get_style_height(lv_obj_get_parent(o), 0), w = lv_obj_get_style_width(o, 0);
    const lv_font_t *fonts[] = {numeric ? &ed_hero_number_font : &mission_hero_font,
                                numeric ? &ed_metric_number_font : &mission_hero_font,
                                numeric ? &wx_number : &mission_hero_font,
                                numeric ? &ed_number_font : &mission_hero_font,
                                &mission_hero_font,
                                &ui_metric_font,
                                &mission_header_font,
                                &ed_section_font,
                                &mission_value_font,
                                &mission_status_font};
    for (unsigned i = 0; i < sizeof(fonts) / sizeof(*fonts); i++) {
        if (fonts[i]->line_height > h)
            continue;
        lv_point_t size;
        lv_text_get_size(&size, text, fonts[i], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x <= w || i == sizeof(fonts) / sizeof(*fonts) - 1) {
            lv_obj_set_style_text_font(o, fonts[i], 0);
            break;
        }
    }
}

void ed_identity(lv_obj_t *o) {
    const char *s = lv_label_get_text(o);
    bool supported = true;
    for (const char *p = s; *p; p++)
        if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/+- ", *p))
            supported = false;
    lv_point_t size;
    lv_text_get_size(&size, s, &contact_call_compact, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (supported && size.x <= lv_obj_get_style_width(o, 0))
        lv_obj_set_style_text_font(o, &contact_call_compact, 0);
    else
        ui_text_fit(o, UI_TYPE_HERO);
}

void ed_scrollable(lv_obj_t *o) {
    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_set_scroll_dir(o, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
}

void ed_button_emphasis(lv_obj_t *button) {
    if (!button || !lv_obj_get_child_count(button))
        return;
    lv_obj_t *label = lv_obj_get_child(button, 0);
    ui_text_fit(label, UI_TYPE_SECTION);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_obj_center(label);
}

void ed_fit_label(lv_obj_t *o, ui_type_role_t role) {
    const lv_font_t *first = role == UI_TYPE_PAGE      ? &ed_heading_font
                             : role == UI_TYPE_SECTION ? &ed_section_font
                                                       : ui_type_font(role);
    const lv_font_t *fonts[] = {first, &mission_value_font, &mission_status_font, &ui_dense_font};
    for (unsigned i = 0; i < 4; i++) {
        if (fonts[i]->line_height > first->line_height)
            continue;
        lv_point_t z;
        lv_text_get_size(&z, lv_label_get_text(o), fonts[i], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (z.x <= lv_obj_get_style_width(o, 0) || i == 3) {
            lv_obj_set_style_text_font(o, fonts[i], 0);
            break;
        }
    }
}

void ed_optical_center(lv_obj_t *o,const lv_font_t *font,int center_y){
 const char *t=lv_label_get_text(o);uint32_t at=0;int top=0,bottom=0;bool ink=false;
 while(t[at]){uint32_t ch=lv_text_encoded_next(t,&at);lv_font_glyph_dsc_t d;if(lv_font_get_glyph_dsc(font,&d,ch,0)&&d.box_h){int b=-d.ofs_y,a=b-d.box_h;if(!ink||a<top)top=a;if(!ink||b>bottom)bottom=b;ink=true;}}
 lv_obj_set_style_text_font(o,font,0);lv_obj_set_height(o,font->line_height);
 int baseline=ink?center_y-(top+bottom)/2:center_y+font->line_height/2-font->base_line;
 lv_obj_set_y(o,baseline-font->line_height+font->base_line);
}
