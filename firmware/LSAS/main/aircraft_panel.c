#include "aircraft_panel.h"
#include "air_space_style.h"
#include "editorial_widget_fonts.h"
#include "editorial_widgets.h"
#include "mission_editorial_fonts.h"
#include <math.h>
#include <stdio.h>

/* One retained draw object, twenty small sector triangles; no transformed layer
 * or per-frame canvas. Targets and bearings stay above this decorative sweep. */
static void sweep_angle(void *object, int32_t angle) {
    if (!object)
        return;
    lv_obj_set_user_data(object, (void *)(uintptr_t)angle);
    lv_obj_invalidate(object);
}
static void sweep_draw(lv_event_t *e) {
    lv_obj_t *o = lv_event_get_target_obj(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    float radius = (lv_area_get_width(&a) - 2) / 2.f, cx = a.x1 + radius + 1,
          cy = a.y1 + radius + 1;
    int angle = (int)(uintptr_t)lv_obj_get_user_data(o);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_obj_get_style_border_color(o, 0);
    d.p[0] = (lv_point_precise_t){cx, cy};
    for (unsigned i = 0; i < 20; i++) {
        float p = (angle - 350 + i * 350.f / 20) * 3.14159265358979323846f / 1800.f;
        float q = (angle - 350 + (i + 1) * 350.f / 20) * 3.14159265358979323846f / 1800.f;
        d.p[1] = (lv_point_precise_t){cx + cosf(p) * radius, cy + sinf(p) * radius};
        d.p[2] = (lv_point_precise_t){cx + cosf(q) * radius, cy + sinf(q) * radius};
        d.opa = (lv_opa_t)((i + 1) * LV_OPA_20 / 20);
        lv_draw_triangle(layer, &d);
    }
    float q = angle * 3.14159265358979323846f / 1800.f;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = d.color;
    line.opa = LV_OPA_80;
    line.width = 2;
    line.p1 = (lv_point_precise_t){cx, cy};
    line.p2 = (lv_point_precise_t){cx + cosf(q) * radius, cy + sinf(q) * radius};
    lv_draw_line(layer, &line);
}
void radar_sweep_add(lv_obj_t *scope, int center_x, int center_y, int radius, uint32_t color,
                     uint32_t duration_ms) {
    lv_obj_t *sweep =
        ed_box(scope, center_x - radius - 1, center_y - radius - 1, 2 * radius + 2, 2 * radius + 2);
    lv_obj_set_style_border_color(sweep, lv_color_hex(color), 0);
    lv_obj_add_event_cb(sweep, sweep_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, sweep);
    lv_anim_set_exec_cb(&animation, sweep_angle);
    lv_anim_set_values(&animation, 0, 3599);
    lv_anim_set_duration(&animation, duration_ms);
    lv_anim_set_repeat_count(&animation, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&animation);
}

void aircraft_panel_geometry(lv_obj_t *scope, int *cx, int *cy, int *radius) {
    int w = lv_obj_get_style_width(scope, 0), h = lv_obj_get_style_height(scope, 0);
    *cx = w / 2;
    *cy = h / 2;
    *radius = (w < h ? w : h) / 2 - 26;
}
bool aircraft_panel_project(lv_obj_t *scope, float distance_nm, float bearing, int *x, int *y) {
    if (!scope || !x || !y || !isfinite(distance_nm) || distance_nm < 0 || !isfinite(bearing))
        return false;
    int cx, cy, r;
    aircraft_panel_geometry(scope, &cx, &cy, &r);
    float angle = (bearing - 90.0f) * 3.14159265358979323846f / 180.0f;
    float radial = fminf(distance_nm / 25.0f, 1.0f) * r;
    *x = cx + (int)lroundf(cosf(angle) * radial);
    *y = cy + (int)lroundf(sinf(angle) * radial);
    return true;
}
static void triangle(lv_layer_t *layer, const lv_area_t *a, uint32_t color, int x1, int y1, int x2,
                     int y2, int x3, int y3) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.opa = LV_OPA_COVER;
    int w = lv_area_get_width(a) - 1, h = lv_area_get_height(a) - 1;
    d.p[0] = (lv_point_precise_t){a->x1 + x1 * w / 100, a->y1 + y1 * h / 100};
    d.p[1] = (lv_point_precise_t){a->x1 + x2 * w / 100, a->y1 + y2 * h / 100};
    d.p[2] = (lv_point_precise_t){a->x1 + x3 * w / 100, a->y1 + y3 * h / 100};
    lv_draw_triangle(layer, &d);
}
static void shape(lv_layer_t *layer, const lv_area_t *a, uint32_t color, int x, int y, int w, int h,
                  int radius) {
    int aw = lv_area_get_width(a) - 1, ah = lv_area_get_height(a) - 1;
    lv_area_t box = {a->x1 + x * aw / 100, a->y1 + y * ah / 100, a->x1 + (x + w) * aw / 100,
                     a->y1 + (y + h) * ah / 100};
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_draw_rect(layer, &d, &box);
}
static void plane_draw(lv_event_t *event) {
    lv_obj_t *o = lv_event_get_target_obj(event);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    lv_layer_t *l = lv_event_get_layer(event);
    uintptr_t value = (uintptr_t)lv_obj_get_user_data(o);
    unsigned kind = (unsigned)(value >> 24) & 3U;
    uint32_t c = (uint32_t)value & 0xFFFFFFU;
    if (kind == 0) {
        shape(l, &a, c, 45, 0, 10, 98, 3);
        shape(l, &a, c, 3, 38, 94, 10, 2);
        shape(l, &a, c, 26, 80, 48, 9, 2);
    } else if (kind == 2) {
        /* Swept-wing jet silhouette with a fuselage and tail, not a triangle. */
        shape(l, &a, c, 44, 0, 12, 98, 3);
        triangle(l, &a, c, 45, 28, 3, 77, 45, 65);
        triangle(l, &a, c, 55, 28, 97, 77, 55, 65);
        triangle(l, &a, c, 45, 77, 25, 97, 45, 89);
        triangle(l, &a, c, 55, 77, 75, 97, 55, 89);
    } else {
        shape(l, &a, c, 43, 0, 14, 98, 4);
        int tip = kind == 1 ? 65 : 53;
        triangle(l, &a, c, 46, 29, 3, tip, 47, 58);
        triangle(l, &a, c, 54, 29, 97, tip, 53, 58);
        triangle(l, &a, c, 3, tip, 47, 64, 47, 58);
        triangle(l, &a, c, 97, tip, 53, 64, 53, 58);
        triangle(l, &a, c, 46, 76, 24, 95, 46, 90);
        triangle(l, &a, c, 54, 76, 76, 95, 54, 90);
    }
}
lv_obj_t *aircraft_panel_glyph_create(lv_obj_t *parent) {
    lv_obj_t *o = as_box(parent, 0, 0, 28, 30, false);
    lv_obj_add_event_cb(o, plane_draw, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}
void aircraft_panel_glyph_set(lv_obj_t *o, unsigned kind, uint32_t color) {
    uintptr_t data = ((uintptr_t)(kind & 3U) << 24) | (color & 0xFFFFFFU);
    if ((uintptr_t)lv_obj_get_user_data(o) != data) {
        lv_obj_set_user_data(o, (void *)data);
        lv_obj_invalidate(o);
    }
}
static void decorate_radar(lv_obj_t *scope) {
    int cx, cy, r;
    aircraft_panel_geometry(scope, &cx, &cy, &r);
    for (int n = 1; n <= 5; n++) {
        int radius = r * n / 5;
        lv_obj_t *ring = ed_box(scope, cx - radius, cy - radius, radius * 2, radius * 2);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, n == 5 ? 2 : 1, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(n == 5 ? 0x92A9B2 : 0x30474F), 0);
    }
    for (unsigned i = 0; i < 2; i++) {
        lv_obj_t *line =
            ed_box(scope, i ? cx : cx - r, i ? cy - r : cy, i ? 1 : 2 * r, i ? 2 * r : 1);
        lv_obj_set_style_bg_color(line, lv_color_hex(0x59717A), 0);
        lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    }
    radar_sweep_add(scope, cx, cy, r, UI_MINT, 4200);
    static const char *const bearings[] = {"000", "030", "060", "090", "120", "150",
                                           "180", "210", "240", "270", "300", "330"};
    for (unsigned i = 0; i < 12; i++) {
        float a = (i * 30.f - 90) * 3.14159265358979323846f / 180.f;
        int x = cx + lroundf(cosf(a) * (r + 19)), y = cy + lroundf(sinf(a) * (r + 19));
        ed_center(ed_text(scope, bearings[i], UI_TYPE_BODY, UI_TEXT, x - 23, y - 11, 46, 24));
        lv_obj_t *tick = ed_box(scope, cx + r - 11, cy, 11, 1);
        lv_obj_set_style_bg_color(tick, lv_color_hex(UI_TEXT), 0);
        lv_obj_set_style_bg_opa(tick, LV_OPA_COVER, 0);
        lv_obj_set_style_transform_pivot_x(tick, -r + 11, 0);
        lv_obj_set_style_transform_rotation(tick, (int)i * 300 - 900, 0);
    }
    ed_center(ed_text(scope, "+", UI_TYPE_SECTION, UI_TEXT, cx - 10, cy - 17, 20, 32));
}
static void star_draw(lv_event_t *event) {
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(event), &a);
    lv_layer_t *layer = lv_event_get_layer(event);
    for (int i = 0; i < 10; i++) {
        float p = ((float)i * 36.f - 90.f) * 3.14159265358979323846f / 180,
              q = (((float)i + 1.f) * 36.f - 90.f) * 3.14159265358979323846f / 180;
        float r = i % 2 ? 21 : 48, t = (i + 1) % 2 ? 21 : 48;
        triangle(layer, &a, AS_AMBER, 50, 50, 50 + cosf(p) * r, 50 + sinf(p) * r, 50 + cosf(q) * t,
                 50 + sinf(q) * t);
    }
}
static void header_star_draw(lv_event_t *e) {
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(e), &a);
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(UI_TEXT);
    d.width = 2;
    for (unsigned i = 0; i < 10; i++) {
        float p = ((float)i * 36.f - 90.f) * 3.14159265358979323846f / 180,
              q = (((float)i + 1.f) * 36.f - 90.f) * 3.14159265358979323846f / 180;
        float r = i % 2 ? 5 : 12, t = (i + 1) % 2 ? 5 : 12;
        d.p1 = (lv_point_precise_t){a.x1 + 13 + cosf(p) * r, a.y1 + 13 + sinf(p) * r};
        d.p2 = (lv_point_precise_t){a.x1 + 13 + cosf(q) * t, a.y1 + 13 + sinf(q) * t};
        lv_draw_line(lv_event_get_layer(e), &d);
    }
}
void aircraft_panel_create(aircraft_panel_widgets_t *out, lv_event_cb_t menu,
                           lv_event_cb_t settings, lv_event_cb_t fleet) {
    lv_obj_t *s = lv_screen_active();
    ed_page(s);
    ed_header_exact(s, "Air Traffic Control", menu, settings);
    /* Header action uses the same 48px invisible target as shared navigation. */
    lv_obj_t *watch = ed_button(s, "Fleet Watch", 744, 5, 204, 48, fleet, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(watch, 0), &ed_section_font, 0);
    lv_obj_t *star = ed_box(watch, 4, 10, 26, 26);
    lv_obj_add_event_cb(star, header_star_draw, LV_EVENT_DRAW_MAIN, NULL);
    ed_text(s, "Regional airspace", UI_TYPE_SECTION, UI_TEXT, 26, 73, 340, 34);
    lv_obj_t *range = ed_text(s, "25 NM", UI_TYPE_BODY, UI_MUTED, 452, 78, 72, 26);
    lv_obj_set_style_text_align(range, LV_TEXT_ALIGN_RIGHT, 0);
    out->scope = ed_box(s, 61, 96, 450, 424);
    decorate_radar(out->scope);
    editorial_rule(s, 552, 72, 1, 450);
    ed_text(s, "Traffic nearby", UI_TYPE_SECTION, UI_TEXT, 576, 73, 420, 34);
    out->count = ed_text(s, "--", UI_TYPE_METRIC, UI_TEXT, 576, 105, 140, 47);
    ed_text(s, "IN RANGE", UI_TYPE_BODY, UI_MUTED, 578, 151, 140, 25);
    editorial_rule(s, 730, 114, 1, 47);
    out->nearest = ed_text(s, "WAITING", UI_TYPE_PAGE, UI_AMBER, 762, 109, 238, 38);
    out->nearest_detail = ed_text(s, "", UI_TYPE_BODY, UI_MUTED, 762, 147, 238, 27);
    ed_text(s, "AIRCRAFT", UI_TYPE_BODY, UI_MUTED, 579, 182, 200, 25);
    lv_obj_t *columns = ed_text(s, "DISTANCE / SPEED", UI_TYPE_BODY, UI_MUTED, 803, 182, 197, 25);
    lv_obj_set_style_text_align(columns, LV_TEXT_ALIGN_RIGHT, 0);
    editorial_rule(s, 572, 206, 428, 1);
    out->list = ed_box(s, 572, 207, 440, 295);
    ed_scrollable(out->list);
    lv_obj_set_style_width(out->list, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(out->list, lv_color_hex(0x93ABB5), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(out->list, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(out->list, 3, LV_PART_SCROLLBAR);
    out->empty = ed_text(out->list, "No traffic data yet", UI_TYPE_BODY, UI_MUTED, 8, 20, 416, 50);
    editorial_rule(s, 16, 537, 992, 1);
    static const char *const names[] = {"Light", "Airliner", "Military", "Other"};
    static const uint32_t colors[] = {0x8FCCDF, UI_MINT, 0xBDA3D0, UI_AMBER};
    for (unsigned i = 0; i < 4; i++) {
        int x = 24 + i * 117;
        lv_obj_t *icon = aircraft_panel_glyph_create(s);
        lv_obj_set_pos(icon, x, 550);
        lv_obj_set_size(icon, i == 0 ? 22 : 28, 27);
        aircraft_panel_glyph_set(icon, i, colors[i]);
        lv_obj_set_style_transform_pivot_x(icon, 13, 0);
        lv_obj_set_style_transform_pivot_y(icon, 13, 0);
        lv_obj_set_style_transform_rotation(icon, 900, 0);
        ed_text(s, names[i], UI_TYPE_BODY, UI_TEXT, x + 33, 550, 87, 27);
    }
    out->source = ed_text(s, "ADS-B · Waiting", UI_TYPE_BODY, UI_MUTED, 575, 554, 430, 29);
    lv_obj_set_style_text_align(out->source, LV_TEXT_ALIGN_RIGHT, 0);
}
void aircraft_panel_create_row(lv_obj_t *list, unsigned index, aircraft_panel_row_t *out) {
    out->button = ed_box(list, 0, index * 59, 426, 59);
    lv_obj_add_flag(out->button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(out->button, lv_color_hex(UI_PRESSED_SURFACE), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(out->button, LV_OPA_COVER, LV_STATE_PRESSED);
    out->glyph = aircraft_panel_glyph_create(out->button);
    lv_obj_set_pos(out->glyph, 10, 14);
    lv_obj_set_size(out->glyph, 31, 33);
    lv_obj_set_style_transform_pivot_x(out->glyph, 15, 0);
    lv_obj_set_style_transform_pivot_y(out->glyph, 16, 0);
    lv_obj_set_style_transform_rotation(out->glyph, 900, 0);
    out->identity = ed_text(out->button, "", UI_TYPE_SECTION, UI_TEXT, 66, 6, 188, 29);
    out->classification = ed_text(out->button, "", UI_TYPE_BODY, UI_MUTED, 66, 32, 186, 24);
    out->favorite = ed_box(out->button, 242, 8, 21, 21);
    lv_obj_add_event_cb(out->favorite, star_draw, LV_EVENT_DRAW_MAIN, NULL);
    out->detail = ed_text(out->button, "", UI_TYPE_BODY, UI_TEXT, 264, 3, 156, 54);
    lv_obj_set_style_text_align(out->detail, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_line_space(out->detail, 3, 0);
    editorial_rule(out->button, 0, 58, 426, 1);
}
void aircraft_panel_update_row(aircraft_panel_row_t *row, const char *identity,
                               const char *classification, unsigned kind, uint32_t color,
                               float distance_nm, const char *altitude, float speed_knots,
                               bool favorite) {
    as_update(row->identity, identity);
    lv_obj_set_width(row->identity, favorite ? 167 : 188);
    ed_fit_label(row->identity, UI_TYPE_SECTION);
    lv_point_t identity_size;
    lv_text_get_size(&identity_size, identity, lv_obj_get_style_text_font(row->identity, 0), 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_obj_set_x(row->favorite, 66 + identity_size.x + 8);
    as_color(row->identity, color);
    const char *names[] = {"Light", "Airliner", "Military", "Other"};
    as_update(row->classification, kind < 4 ? names[kind] : classification);
    aircraft_panel_glyph_set(row->glyph, kind, color);
    const int widths[] = {24, 34, 30, 27}, heights[] = {26, 36, 34, 30};
    unsigned k = kind < 4 ? kind : 3;
    lv_obj_set_size(row->glyph, widths[k], heights[k]);
    lv_obj_set_pos(row->glyph, 10 + (34 - widths[k]) / 2, (59 - heights[k]) / 2);
    lv_obj_set_style_transform_pivot_x(row->glyph, widths[k] / 2, 0);
    lv_obj_set_style_transform_pivot_y(row->glyph, heights[k] / 2, 0);
    if (favorite)
        lv_obj_remove_flag(row->favorite, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(row->favorite, LV_OBJ_FLAG_HIDDEN);
    char text[112], speed[24], distance[24];
    if (isfinite(speed_knots))
        snprintf(speed, sizeof(speed), "%.0f kt", speed_knots);
    else
        snprintf(speed, sizeof(speed), "-- kt");
    if (isfinite(distance_nm) && distance_nm >= 0)
        snprintf(distance, sizeof(distance), "%.1f NM", distance_nm);
    else
        snprintf(distance, sizeof(distance), "-- NM");
    snprintf(text, sizeof(text), "%s\n%s · %s", distance, altitude, speed);
    as_update(row->detail, text);
}
