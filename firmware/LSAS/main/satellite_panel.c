#include "satellite_panel.h"
#include "air_space_style.h"
#include "aircraft_panel.h"
#include "editorial_widgets.h"
#include "satellite_pass_view.h"
#include <math.h>
#include <stdio.h>
static void sky_geometry(lv_obj_t *sky, int *cx, int *cy, int *radius) {
    int w = lv_obj_get_style_width(sky, 0), h = lv_obj_get_style_height(sky, 0);
    *cx = w / 2;
    *cy = h / 2;
    *radius = (w < h ? w : h) / 2 - 26;
}
bool satellite_panel_project(lv_obj_t *sky, float azimuth, float elevation, int *x, int *y) {
    if (!sky || !x || !y || !isfinite(azimuth) || !isfinite(elevation) || elevation < 0)
        return false;
    int cx, cy, r;
    sky_geometry(sky, &cx, &cy, &r);
    float a = (azimuth - 90) * 3.14159265358979323846f / 180;
    float radial = (90 - fminf(90, elevation)) / 90 * r;
    *x = cx + lroundf(cosf(a) * radial);
    *y = cy + lroundf(sinf(a) * radial);
    return true;
}
static void solid(lv_obj_t *p, int x, int y, int w, int h, uint32_t color) {
    lv_obj_t *o = ed_box(p, x, y, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
}
void satellite_panel_create(satellite_panel_t *p, lv_event_cb_t menu, lv_event_cb_t settings,
                            lv_event_cb_t dossier) {
    memset(p, 0, sizeof(*p));
    lv_obj_t *s = lv_screen_active();
    ed_page(s);
    ed_header_exact(s, "Satellite Operations", menu, settings);
    p->status_lamp = ed_box(s, 710, 23, 10, 10);
    lv_obj_set_style_radius(p->status_lamp, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(p->status_lamp, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(p->status_lamp, lv_color_hex(UI_AMBER), 0);
    p->source = ed_text(s, "Orbit data · Waiting", UI_TYPE_BODY, UI_MUTED, 727, 15, 225, 29);
    lv_obj_set_style_text_align(p->source, LV_TEXT_ALIGN_RIGHT, 0);
    ed_text(s, "Local sky", UI_TYPE_SECTION, UI_TEXT, 25, 74, 220, 33);
    p->count = ed_text(s, "-- above horizon", UI_TYPE_BODY, UI_MINT, 310, 78, 190, 27);
    lv_obj_set_style_text_align(p->count, LV_TEXT_ALIGN_RIGHT, 0);
    p->sky = ed_box(s, 57, 100, 412, 400);
    int cx, cy, r;
    sky_geometry(p->sky, &cx, &cy, &r);
    for (int n = 1; n <= 3; n++) {
        int radius = r * n / 3;
        lv_obj_t *ring = ed_box(p->sky, cx - radius, cy - radius, radius * 2, radius * 2);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, n == 3 ? 2 : 1, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(n == 3 ? 0x92A9B2 : 0x405964), 0);
    }
    solid(p->sky, cx - r, cy, 2 * r, 1, 0x59717A);
    solid(p->sky, cx, cy - r, 1, 2 * r, 0x59717A);
    /* Sky is a measured azimuth/elevation plot, not an RF radar. */
    const char *dirs[] = {"N", "E", "S", "W"};
    int dx[] = {0, r + 18, 0, -r - 18}, dy[] = {-r - 18, 0, r + 18, 0};
    for (int i = 0; i < 4; i++)
        ed_center(ed_text(p->sky, dirs[i], UI_TYPE_BODY, UI_TEXT, cx + dx[i] - 13, cy + dy[i] - 13,
                          26, 27));
    const char *elev[] = {"0°", "30°", "60°", "90°"};
    for (int n = 0; n < 4; n++)
        ed_text(p->sky, elev[n], UI_TYPE_BODY, UI_TEXT, cx + (n==0?48:7), cy - r + r * n / 3 - (n==0?16:11), 48, 24);
    ed_center(ed_text(s, "Above-horizon objects only", UI_TYPE_BODY, UI_MUTED, 55, 512, 420, 27));
    for (unsigned i = 0; i < SATELLITE_COUNT; i++) {
        p->markers[i] = ed_box(p->sky, 0, 0, 36, 26);
        solid(p->markers[i], 0, 7, 12, 13, UI_MINT);
        solid(p->markers[i], 24, 7, 12, 13, UI_MINT);
        solid(p->markers[i], 11, 11, 14, 4, UI_TEXT);
        solid(p->markers[i], 14, 3, 8, 20, UI_TEXT);
        for (unsigned j = 0; j < 2; j++) {
            int base = j ? 24 : 0;
            solid(p->markers[i], base + 4, 7, 1, 13, UI_PAGE_SURFACE);
            solid(p->markers[i], base + 8, 7, 1, 13, UI_PAGE_SURFACE);
            solid(p->markers[i], base, 13, 12, 1, UI_PAGE_SURFACE);
        }
        lv_obj_set_style_transform_pivot_x(p->markers[i], 18, 0);
        lv_obj_set_style_transform_pivot_y(p->markers[i], 13, 0);
        lv_obj_set_style_transform_rotation(p->markers[i], -300, 0);
        p->dots[i] = ed_box(p->sky, 0, 0, 8, 8);
        lv_obj_set_style_bg_color(p->dots[i], lv_color_hex(UI_MINT), 0);
        lv_obj_set_style_bg_opa(p->dots[i], LV_OPA_TRANSP, 0);
        p->labels[i] = ed_text(p->sky, "", UI_TYPE_BODY, UI_MINT, 0, 0, 112, 25);
        lv_obj_add_flag(p->markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->dots[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->labels[i], LV_OBJ_FLAG_HIDDEN);
    }
    editorial_rule(s, 521, 72, 1, 466);
    ed_text(s, "Passes", UI_TYPE_SECTION, UI_TEXT, 545, 74, 280, 34);
    lv_obj_t *tz = ed_text(s, "LOCAL TIME", UI_TYPE_BODY, UI_MUTED, 876, 74, 126, 27);
    lv_obj_set_style_text_align(tz, LV_TEXT_ALIGN_RIGHT, 0);
    ed_text(s, "Active first · Tap for dossier", UI_TYPE_BODY, UI_MUTED, 545, 103, 450, 27);
    p->list = ed_box(s, 545, 137, 464, 351);
    ed_scrollable(p->list);
    lv_obj_set_style_width(p->list, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(p->list, lv_color_hex(0x93ABB5), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(p->list, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(p->list, 3, LV_PART_SCROLLBAR);
    p->empty = ed_text(p->list, "Waiting for orbit data…", UI_TYPE_BODY, UI_MUTED, 0, 16, 440, 55);
    for (unsigned i = 0; i < SATELLITE_COUNT; i++) {
        p->rows[i] = ed_box(p->list, 0, i * 73, 452, 73);
        lv_obj_add_flag(p->rows[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(p->rows[i], lv_color_hex(UI_PRESSED_SURFACE), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(p->rows[i], LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_add_event_cb(p->rows[i], dossier, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
        p->names[i] = ed_text(p->rows[i], "--", UI_TYPE_SECTION, UI_TEXT, 0, 2, 212, 32);
        p->badges[i] = ed_text(p->rows[i], "UPCOMING", UI_TYPE_BODY, UI_MUTED, 20, 34, 190, 28);
        p->pointing[i] = ed_box(p->rows[i], 5, 43, 10, 10);
        lv_obj_set_style_radius(p->pointing[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(p->pointing[i], LV_OPA_COVER, 0);
        p->details[i] = ed_text(p->rows[i], "", UI_TYPE_BODY, UI_TEXT, 217, 6, 235, 56);
        lv_obj_set_style_text_line_space(p->details[i], 5, 0);
        editorial_rule(p->rows[i], 0, 72, 452, 1);
        lv_obj_add_flag(p->rows[i], LV_OBJ_FLAG_HIDDEN);
    }
    editorial_rule(s, 16, 553, 992, 1);
    ed_text(s, "Predicted visibility, not transmitter availability", UI_TYPE_BODY, UI_MUTED, 20,
            564, 670, 24);
    p->age = ed_text(s, "TLE age · Unknown", UI_TYPE_BODY, UI_MUTED, 750, 564, 252, 24);
    lv_obj_set_style_text_align(p->age, LV_TEXT_ALIGN_RIGHT, 0);
}
void satellite_panel_sync_colors(satellite_panel_t *p, const satellite_snapshot_t *snapshot) {
    uint32_t ids[SATELLITE_COUNT] = {0};
    size_t n = 0;
    for (unsigned i = 0; i < SATELLITE_COUNT; i++)
        if (satellite_pass_in_progress(&snapshot->satellites[i]))
            ids[n++] = snapshot->satellites[i].catalog_number;
    satellite_colors_sync(&p->colors, ids, n);
}
void satellite_panel_marker(satellite_panel_t *p, unsigned i, const satellite_record_t *sat) {
    if (i >= SATELLITE_COUNT)
        return;
    int x, y;
    if (!satellite_pass_in_progress(sat) ||
        !satellite_panel_project(p->sky, sat->azimuth, sat->elevation, &x, &y)) {
        lv_obj_add_flag(p->markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->dots[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->labels[i], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    uint32_t c = satellite_colors_get(&p->colors, sat->catalog_number);
    lv_obj_set_pos(p->markers[i], x - 18, y - 13);
    lv_obj_set_pos(p->dots[i], x - 4, y - 4);
    for (unsigned j = 0; j < 2; j++)
        lv_obj_set_style_bg_color(lv_obj_get_child(p->markers[i], j), lv_color_hex(c), 0);
    lv_obj_set_style_bg_color(p->dots[i], lv_color_hex(c), 0);
    as_update(p->labels[i], sat->catalog_number == 25544 ? "ISS" : sat->name);
    lv_point_t label_size;
    lv_text_get_size(&label_size, lv_label_get_text(p->labels[i]), ui_type_font(UI_TYPE_BODY), 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int label_w = label_size.x + 4;
    if (label_w > 112)
        label_w = 112;
    lv_obj_set_width(p->labels[i], label_w);
    as_color(p->labels[i], c);
    int lx = x + 25, ly = y + 3;
    if (lx + label_w > lv_obj_get_style_width(p->sky, 0))
        lx = x - label_w - 14;
    if (ly + 25 > lv_obj_get_style_height(p->sky, 0))
        ly = y - 30;
    lv_obj_set_pos(p->labels[i], lx < 0 ? 0 : lx, ly < 0 ? 0 : ly);
    lv_obj_remove_flag(p->labels[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(p->markers[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(p->dots[i], LV_OBJ_FLAG_HIDDEN);
}
void satellite_panel_row(satellite_panel_t *p, unsigned row, const satellite_record_t *sat,
                         bool active, bool next, const char *when) {
    if (row >= SATELLITE_COUNT)
        return;
    uint32_t accent = active ? satellite_colors_get(&p->colors, sat->catalog_number)
                      : next ? AS_AMBER
                             : AS_MUTED;
    as_update(p->names[row], sat->name);
    ed_fit_label(p->names[row], UI_TYPE_SECTION);
    as_color(p->names[row], AS_WHITE);
    as_update(p->badges[row], active ? "IN PASS" : next ? "NEXT" : "UPCOMING");
    as_color(p->badges[row], accent);
    lv_obj_set_style_bg_opa(p->badges[row], LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(p->pointing[row], lv_color_hex(accent), 0);
    if (!lv_color_eq(lv_obj_get_style_bg_color(p->badges[row], 0), lv_color_hex(accent)))
        lv_obj_set_style_bg_color(p->badges[row], lv_color_hex(accent), 0);
    char text[180];
    if (active) {
        if (isfinite(sat->range_km) && sat->range_km > 0)
            snprintf(text, sizeof(text), "EL %.0f° · AZ %03.0f°\nRange %.0f km", sat->elevation,
                     sat->azimuth, sat->range_km);
        else
            snprintf(text, sizeof(text), "EL %.0f° · AZ %03.0f°", sat->elevation, sat->azimuth);
    } else {
        unsigned duration = sat->los_utc > sat->aos_utc ? (sat->los_utc - sat->aos_utc) / 60 : 0;
        snprintf(text, sizeof(text), "%s · Max %.0f°\n%u min · AOS %03.0f° / LOS %03.0f°", when,
                 sat->max_elevation, duration, sat->aos_azimuth, sat->los_azimuth);
    }
    as_update(p->details[row], text);
    as_color(p->details[row], AS_WHITE);
    lv_obj_remove_flag(p->rows[row], LV_OBJ_FLAG_HIDDEN);
}
void satellite_panel_unavailable(satellite_panel_t *p) {
    as_update(p->count, "-- ABOVE HORIZON");
    for (unsigned i = 0; i < SATELLITE_COUNT; i++) {
        lv_obj_add_flag(p->markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->dots[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->rows[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(p->labels[i], LV_OBJ_FLAG_HIDDEN);
    }
    as_update(p->empty, "ORBIT DATA UNAVAILABLE");
    lv_obj_remove_flag(p->empty, LV_OBJ_FLAG_HIDDEN);
}

void satellite_panel_source(satellite_panel_t *p, const char *text, uint32_t color) {
    as_update(p->source, text);
    ed_fit_label(p->source, UI_TYPE_BODY);
    as_color(p->source, color);
    lv_point_t z;
    lv_text_get_size(&z, text, lv_obj_get_style_text_font(p->source, 0), 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    lv_obj_set_x(p->status_lamp, 952 - z.x - 18);
    lv_obj_set_style_bg_color(p->status_lamp, lv_color_hex(color), 0);
}
