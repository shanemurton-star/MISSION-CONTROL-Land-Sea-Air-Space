#include "maritime_live.h"
#include "app_graphics.h"
#include "editorial_widget_fonts.h"
#include "editorial_widgets.h"
#include "maritime_profile.h"
#include "maritime_viewport.h"
#include "mission_home.h"
#include "sharp_map.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "waterway_detail.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#define CYAN 0x63DBF2
#define WHITE UI_TEXT
#define MUTED UI_MUTED
#define AMBER 0xF5BD64
#define MAX_AGE 1800
extern const lv_image_dsc_t great_lakes_basemap, great_lakes_overview, maritime_overview_cargo;
static const char *const lake_names[] = {"SUPERIOR", "MICHIGAN", "HURON", "ERIE", "ONTARIO"};
typedef struct {
    lv_obj_t *map, *image, *zoom_label, *feature_art, *root, *source, *lamp, *kpis[5],
        *markers[MARITIME_MAX_VESSELS], *symbols[MARITIME_MAX_VESSELS];
    sharp_map_view_t *sharp;
    lv_obj_t *map_labels[12];
    lv_obj_t *feature_image, *feature_name, *feature_type, *feature_speed, *feature_course,
        *feature_age, *receipt, *callout;
    vessel_art_class_t feature_family;
    uint32_t selected;
    lv_obj_t *lakes[5], *waters[5], *water_sources[5], *featured, *feature_text, *conditions,
        *footer;
    maritime_snapshot_t snapshot;
    maritime_status_t status;
    int64_t now, rendered;
    size_t visible[MARITIME_MAX_VESSELS], count;
    bool current, dragging, moved;
    lv_point_t press, last;
    maritime_viewport_t viewport;
    int projected_x[40], projected_y[40];
    uint32_t projected_id[40];
} maritime_live_state_t;
/* One bounded allocation reused across page visits; callbacks run on the UI task. */
static maritime_live_state_t *ui_storage;
#define ui (*ui_storage)
static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(0x0D2437), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    ui_theme_panel(o, 1);
    lv_obj_set_style_radius(o, 8, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
static lv_obj_t *label(lv_obj_t *p, const char *s, int x, int y, int w, const lv_font_t *f,
                       uint32_t c) {
    lv_obj_t *o = lv_label_create(p);
    lv_label_set_text(o, s);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_width(o, w);
    lv_obj_set_style_text_font(o, f, 0);
    lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
    return o;
}
static void set(lv_obj_t *o, const char *s) {
    if (strcmp(lv_label_get_text(o), s))
        lv_label_set_text(o, s);
}
static void bind(lv_obj_t *o, lv_event_cb_t cb, unsigned i) {
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_PRESSED_SURFACE), LV_STATE_PRESSED);
    lv_obj_add_event_cb(o, cb, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
}
static bool recent(int64_t at, int max_age) {
    return ui.now > 1704067200 && at > 0 && at <= ui.now + 30 && ui.now - at <= max_age;
}
static long long age(int64_t at) { return ui.now >= at ? (long long)(ui.now - at) : 0; }
static bool vessel_visible(const maritime_vessel_t *v) {
    return v->mmsi && isfinite(v->latitude) && isfinite(v->longitude) && v->latitude >= 41 &&
           v->latitude <= 49.1 && v->longitude >= -92.6 && v->longitude <= -73.5 &&
           recent(v->position_received_at_utc, MAX_AGE);
}
static unsigned motion(const maritime_vessel_t *v) {
    if (v->navigation_status == 1)
        return 1; // AIS-reported anchored, not an inferred lock queue.
    if (v->navigation_status == 5)
        return 2;
    if (isfinite(v->speed_knots) && v->speed_knots > 0.5f && v->speed_knots < 102.3f)
        return 0;
    return 3;
}
/* Regional grouping only. Connector traffic is counted with the adjacent lake;
 * this is never presented as a shoreline or geofence containment test. */
static unsigned lake(const maritime_vessel_t *v) {
    if (v->latitude > 46.3 && v->longitude < -84.5)
        return 0;
    if (v->longitude < -84.8)
        return 1;
    if (v->latitude > 43.0 && v->longitude < -79.8)
        return 2;
    if (v->latitude < 43.15)
        return 3;
    return 4;
}
static void close_modal(lv_event_t *e) {
    lv_obj_delete(lv_obj_get_parent(lv_event_get_target_obj(e)));
}
static lv_obj_t *modal(const char *title) {
    lv_obj_t *o = box(lv_screen_active(), 64, 90, 840, 430);
    lv_obj_move_foreground(o);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 1024);
    label(o, title, 22, 20, 790, &lv_font_montserrat_24, WHITE);
    label(o, ui.current ? "AIS RECEIVED / COVERAGE VARIES" : "SAVED OR STALE / CHECK RECEIPT AGE",
          22, 57, 790, &lv_font_montserrat_16, AMBER);
    lv_obj_t *b = box(o, 650, 360, 164, 48);
    label(b, "CLOSE", 46, 14, 100, &lv_font_montserrat_16, CYAN);
    bind(b, close_modal, 0);
    return o;
}
static void feature_update(void);
static void show_vessel(unsigned slot) {
    if (slot >= ui.count)
        return;
    /* Format immediately: an open detail remains a timestamped snapshot even as
     * the pooled dashboard receives the next HTTP response. */
    const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[slot]];
    ui.selected = v->mmsi;
    feature_update();
    maritime_profile_open(v, ui.now);
}
static void vessel_mmsi_detail(lv_event_t *e) {
    uint32_t mmsi = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    for (size_t i = 0; i < ui.count; i++)
        if (ui.snapshot.vessels[ui.visible[i]].mmsi == mmsi) {
            // A roster can outlive a dashboard update: resolve identity, never an old slot.
            show_vessel((unsigned)i);
            return;
        }
    lv_obj_t *o = modal("CONTACT NO LONGER RECENT");
    label(o, "This contact has aged out of the displayed AIS sample.", 24, 110, 786,
          &lv_font_montserrat_20, MUTED);
}
static void featured_detail(lv_event_t *e) {
    uint32_t id = (uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    for (size_t i = 0; i < ui.count; i++)
        if (ui.snapshot.vessels[ui.visible[i]].mmsi == id) {
            show_vessel(i);
            return;
        }
}
static void lake_detail(lv_event_t *e) {
    unsigned l = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    if (l >= 5)
        return;
    lv_obj_t *o = modal(lake_names[l]);
    label(o,
          "REGIONAL AIS SAMPLE / tap a contact\nConnector grouping is approximate. Port occupancy "
          "is unavailable.",
          24, 94, 790, &lv_font_montserrat_16, MUTED);
    lv_obj_t *list = box(o, 24, 148, 790, 198);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    unsigned row = 0;
    for (size_t i = 0; i < ui.count; i++)
        if (lake(&ui.snapshot.vessels[ui.visible[i]]) == l) {
            const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[i]];
            char s[100];
            snprintf(s, sizeof(s), "%.39s / received %lld s ago",
                     v->name[0] ? v->name : "UNNAMED CONTACT", age(v->position_received_at_utc));
            lv_obj_t *b = box(list, 6, 6 + (int)row * 52, 764, 46);
            label(b, s, 10, 12, 744, &lv_font_montserrat_16, CYAN);
            bind(b, vessel_mmsi_detail, v->mmsi);
            row++;
        }
    if (!row)
        label(list, "No recent AIS contacts in this regional sample.", 12, 16, 750,
              &lv_font_montserrat_16, MUTED);
}
static bool gauge_current(int index) {
    return index >= 0 && ui.snapshot.waterways[index].valid &&
           isfinite(ui.snapshot.waterways[index].level_m_igld85) &&
           recent(ui.snapshot.waterways[index].level_observed_at_utc, 1200);
}
static void water_detail(lv_event_t *e) {
    unsigned w = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    if (w >= 5)
        return;
    waterway_detail_open(w, &ui.snapshot, ui.now);
}
static void ports_detail(lv_event_t *e);
static void conditions_detail(lv_event_t *e) {
    (void)e;
    lv_obj_t *o = modal("NOAA WATER LEVEL STATIONS");
    for (unsigned i = 0; i < 5; i++) {
        const maritime_waterway_t *w = &ui.snapshot.waterways[i];
        char s[180];
        if (gauge_current((int)i))
            snprintf(s, sizeof(s), "%.31s: %.3f m IGLD85 / %lld min ago", w->station_name,
                     w->level_m_igld85, age(w->level_observed_at_utc) / 60);
        else
            snprintf(s, sizeof(s), "%s: unavailable or stale",
                     (const char *[]){"S.W. PIER 9076070", "NIAGARA INTAKE 9063012",
                                      "OGDENSBURG 8311030", "WYANDOTTE 9044030",
                                      "ST. CLAIR 9014080"}[i]);
        label(o, s, 24, 100 + (int)i * 42, 786, &lv_font_montserrat_16, WHITE);
    }
    label(o, "Station readings, not lake-wide averages.\nWind and wave feeds are not connected.",
          24, 312, 786, &lv_font_montserrat_16, MUTED);
    ed_button(o, "Port activity · Not connected", 24, 363, 450, 44, ports_detail, NULL);
}
static void ports_detail(lv_event_t *e) {
    (void)e;
    lv_obj_t *o = modal("PORT ACTIVITY / UNAVAILABLE");
    label(o,
          "Port calls and berth occupancy are not verified.\n\nAIS-reported destinations appear in "
          "vessel details.\nThey do not confirm an arrival or occupied berth.",
          24, 110, 786, &lv_font_montserrat_20, WHITE);
}
static const struct {
    const char *text;
    double lat, lon;
    unsigned min_zoom;
    int width;
} overview_places[] = {{"Superior", 47.5, -88.3, 1, 104},       {"Michigan", 44.2, -87.0, 1, 104},
                       {"Huron", 44.75, -82.5, 1, 92},          {"Erie", 42.1, -81.2, 1, 84},
                       {"Ontario", 43.65, -77.8, 1, 100},       {"CANADA", 47.7, -80.3, 1, 130},
                       {"UNITED STATES", 43.4, -92.2, 1, 160}, {"DETROIT", 42.33, -83.05, 2, 80},
                       {"SOO LOCKS", 46.50, -84.35, 2, 90},     {"TORONTO", 43.65, -79.38, 2, 80},
                       {"DULUTH", 46.78, -92.1, 2, 70},         {"CHICAGO", 41.88, -87.63, 2, 80}};
static void render_map(void);
static void glyph(lv_event_t *e) {
    unsigned slot = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    if (slot >= ui.count)
        return;
    const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[slot]];
    unsigned m = motion(v);
    uint32_t color = !ui.current || !recent(v->position_received_at_utc, 300) ? UI_MUTED
                     : m == 0                                                 ? UI_MINT
                     : m == 1                                                 ? UI_AMBER
                     : m == 2                                                 ? 0xBDA3D0
                                                                              : UI_MUTED;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(e), &a);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(color);
    line.width = 2;
    if (m == 0 && v->heading >= 360 &&
        (!isfinite(v->course) || v->course < 0 || v->course >= 360)) {
        lv_draw_arc_dsc_t arc;
        lv_draw_arc_dsc_init(&arc);
        arc.center = (lv_point_t){a.x1 + 6, a.y1 + 6};
        arc.radius = 4;
        arc.width = 2;
        arc.color = line.color;
        arc.start_angle = 0;
        arc.end_angle = 360;
        lv_draw_arc(lv_event_get_layer(e), &arc);
        return;
    }
    const int shapes[4][6][4] = {
        {{0, 0}, {0, 0}},
        {{6, 0, 6, 11}, {2, 5, 10, 5}, {1, 8, 6, 12}, {6, 12, 11, 8}},
        {{1, 3, 11, 3}, {1, 3, 3, 10}, {3, 10, 9, 10}, {9, 10, 11, 3}, {6, 0, 6, 3}},
        {{6, 1, 11, 6}, {11, 6, 6, 11}, {6, 11, 1, 6}, {1, 6, 6, 1}}};
    if (m) {
        for (unsigned i = 0; i < (m == 2 ? 5 : 4); i++) {
            line.p1 = (lv_point_precise_t){a.x1 + shapes[m][i][0], a.y1 + shapes[m][i][1]};
            line.p2 = (lv_point_precise_t){a.x1 + shapes[m][i][2], a.y1 + shapes[m][i][3]};
            lv_draw_line(lv_event_get_layer(e), &line);
        }
    } else {
        double heading = v->heading < 360                                           ? v->heading
                         : isfinite(v->course) && v->course >= 0 && v->course < 360 ? v->course
                                                                                    : 0;
        double angle = heading * 3.141592653589793 / 180;
        const int hull[][2] = {{0, -6}, {4, 4}, {0, 2}, {-4, 4}, {0, -6}};
        for (unsigned i = 0; i < 4; i++) {
            line.p1 =
                (lv_point_precise_t){a.x1 + 6 + hull[i][0] * cos(angle) - hull[i][1] * sin(angle),
                                     a.y1 + 6 + hull[i][0] * sin(angle) + hull[i][1] * cos(angle)};
            line.p2 = (lv_point_precise_t){
                a.x1 + 6 + hull[i + 1][0] * cos(angle) - hull[i + 1][1] * sin(angle),
                a.y1 + 6 + hull[i + 1][0] * sin(angle) + hull[i + 1][1] * cos(angle)};
            lv_draw_line(lv_event_get_layer(e), &line);
        }
    }
}
static void map_pointer(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_active();
    if (!indev)
        return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        ui.press = ui.last = point;
        ui.dragging = true;
        ui.moved = false;
    } else if (code == LV_EVENT_PRESSING && ui.dragging) {
        if (abs(point.x - ui.press.x) + abs(point.y - ui.press.y) > 8)
            ui.moved = true;
        if (ui.moved) {
            maritime_viewport_pan(&ui.viewport, point.x - ui.last.x, point.y - ui.last.y);
            render_map();
        }
        ui.last = point;
    } else if (code == LV_EVENT_RELEASED)
        ui.dragging = false;
    else if (code == LV_EVENT_SHORT_CLICKED && !ui.moved) {
        lv_area_t a;
        lv_obj_get_coords(ui.map, &a);
        size_t choices[40];
        size_t n = maritime_viewport_hits(ui.projected_x, ui.projected_y, ui.projected_id, ui.count,
                                          point.x - a.x1, point.y - a.y1, choices, 40);
        if (!n) {
            for (unsigned j = 0; j < 5; j++) {
                lv_area_t label_area;
                lv_obj_get_coords(ui.map_labels[j], &label_area);
                if (!lv_obj_has_flag(ui.map_labels[j], LV_OBJ_FLAG_HIDDEN) &&
                    point.x >= label_area.x1 - 5 && point.x <= label_area.x2 + 5 &&
                    point.y >= label_area.y1 - 10 && point.y <= label_area.y2 + 10) {
                    lv_obj_send_event(ui.map_labels[j], LV_EVENT_SHORT_CLICKED, NULL);
                    break;
                }
            }
        } else if (n == 1)
            show_vessel(choices[0]);
        else if (n > 1) {
            lv_obj_t *card = modal("NEARBY AIS CONTACTS / CHOOSE A VESSEL");
            lv_obj_t *list = box(card, 20, 90, 790, 250);
            lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
            for (size_t i = 0; i < n; i++) {
                const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[choices[i]]];
                lv_obj_t *row = box(list, 4, i * 50, 770, 46);
                char text[100];
                snprintf(text, sizeof(text), "%s / MMSI %lu", v->name[0] ? v->name : "UNNAMED",
                         (unsigned long)v->mmsi);
                label(row, text, 8, 10, 750, &lv_font_montserrat_16, WHITE);
                bind(row, vessel_mmsi_detail, v->mmsi);
            }
        }
    }
}
static void zoom(lv_event_t *e) {
    int step = (int)(intptr_t)lv_event_get_user_data(e);
    if (!step) {
        ui.viewport.pan_x = ui.viewport.pan_y = 0;
        maritime_viewport_zoom(&ui.viewport, 1);
    } else
        maritime_viewport_zoom(&ui.viewport,
                               step > 0 ? (ui.viewport.zoom < 4 ? ui.viewport.zoom * 2 : 4)
                                        : (ui.viewport.zoom > 1 ? ui.viewport.zoom / 2 : 1));
    render_map();
}
static void render_map(void) {
    if (!ui.map)
        return;
    int x, y, scale;
    maritime_viewport_image(&ui.viewport, &x, &y, &scale);
    lv_image_set_pivot(ui.image, 0, 0);
    lv_image_set_scale(ui.image, scale / 2);
    lv_obj_set_pos(ui.image, x, y);
    sharp_map_set(ui.sharp, x, y, scale / 256., scale / 256.);
    for (unsigned j = 0; j < 12; j++) {
        const typeof(*overview_places) *p = &overview_places[j];
        int lx, ly;
        if (ui.viewport.zoom < (int)p->min_zoom ||
            !maritime_viewport_project(&ui.viewport, p->lat, p->lon, &lx, &ly)) {
            lv_obj_add_flag(ui.map_labels[j], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_set_pos(ui.map_labels[j], lx - p->width / 2, ly - 7);
        lv_obj_remove_flag(ui.map_labels[j], LV_OBJ_FLAG_HIDDEN);
    }
    char text[20];
    snprintf(text, sizeof(text), "%dx / drag to pan", ui.viewport.zoom);
    set(ui.zoom_label, text);
    for (size_t i = 0; i < 40; i++) {
        ui.projected_x[i] = ui.projected_y[i] = -10000;
        ui.projected_id[i] = 0;
        if (i >= ui.count) {
            lv_obj_add_flag(ui.markers[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[i]];
        ui.projected_id[i] = v->mmsi;
        if (!maritime_viewport_project(&ui.viewport, v->latitude, v->longitude, &x, &y)) {
            lv_obj_add_flag(ui.markers[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        ui.projected_x[i] = x;
        ui.projected_y[i] = y;
        lv_obj_set_pos(ui.markers[i], x - 6, y - 6);
        lv_obj_remove_flag(ui.markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(ui.markers[i]);
    }
    if (ui.callout) {
        bool shown = false;
        for (size_t i = 0; i < ui.count; i++)
            if (ui.snapshot.vessels[ui.visible[i]].mmsi == ui.selected && ui.projected_x[i] >= 0) {
                const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[i]];
                set(ui.callout, v->name[0] ? v->name : "Unnamed contact");
                int lx = ui.projected_x[i] + 16, ly = ui.projected_y[i] - 30;
                if (lx > 470)
                    lx = 470;
                if (ly < 0)
                    ly = 0;
                lv_obj_set_pos(ui.callout, lx, ly);
                shown = true;
                break;
            }
        if (shown)
            lv_obj_remove_flag(ui.callout, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(ui.callout, LV_OBJ_FLAG_HIDDEN);
    }
}

static void legend_draw(lv_event_t *e) {
    unsigned kind = (uintptr_t)lv_event_get_user_data(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(e), &a);
    lv_layer_t *layer = lv_event_get_layer(e);
    const uint32_t colors[] = {UI_MINT, UI_AMBER, 0xBDA3D0, UI_MUTED};
    if (kind == 0 || kind == 3) {
        lv_draw_triangle_dsc_t d;
        lv_draw_triangle_dsc_init(&d);
        d.color = lv_color_hex(colors[kind]);
        d.opa = LV_OPA_COVER;
        d.p[0] = (lv_point_precise_t){a.x1 + 7, a.y1};
        d.p[1] = (lv_point_precise_t){a.x1, a.y1 + (kind == 3 ? 7 : 13)};
        d.p[2] = (lv_point_precise_t){a.x1 + 13, a.y1 + (kind == 3 ? 7 : 10)};
        lv_draw_triangle(layer, &d);
        if (kind == 3) {
            d.p[0] = (lv_point_precise_t){a.x1 + 7, a.y1 + 14};
            d.p[1] = (lv_point_precise_t){a.x1, a.y1 + 7};
            d.p[2] = (lv_point_precise_t){a.x1 + 14, a.y1 + 7};
            lv_draw_triangle(layer, &d);
        }
    } else if (kind == 2) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(colors[kind]);
        d.bg_opa = LV_OPA_COVER;
        lv_draw_rect(layer, &d, &a);
    } else {
        const int q[][4] = {{7, 0, 7, 13}, {2, 5, 12, 5}, {1, 8, 7, 13}, {7, 13, 13, 8}};
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = lv_color_hex(colors[kind]);
        d.width = 2;
        for (unsigned i = 0; i < 4; i++) {
            d.p1 = (lv_point_precise_t){a.x1 + q[i][0], a.y1 + q[i][1]};
            d.p2 = (lv_point_precise_t){a.x1 + q[i][2], a.y1 + q[i][3]};
            lv_draw_line(layer, &d);
        }
    }
}
static void destroyed(lv_event_t *e) {
    (void)e;
    ui.root = NULL;
    ui.source = NULL;
}
bool maritime_live_active(void) { return ui_storage && ui.root != NULL; }
void maritime_live_create(lv_obj_t *parent, lv_obj_t *source, lv_obj_t *lamp) {
    if (!ui_storage) {
#ifdef ESP_PLATFORM
        ui_storage = heap_caps_calloc(1, sizeof(*ui_storage), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
        ui_storage = calloc(1, sizeof(*ui_storage));
#endif
    }
    if (!ui_storage) {
        ed_text(parent, "Maritime display memory unavailable", UI_TYPE_BODY, UI_MUTED, 24, 100, 920,
                40);
        return;
    }
    memset(&ui, 0, sizeof(ui));
    ui.source = source;
    ui.lamp = lamp;
    ui.status = MARITIME_LOADING;
    if (!ui.lamp) {
        ui.lamp = ed_box(parent, 818, 23, 10, 10);
        lv_obj_set_style_radius(ui.lamp, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(ui.lamp, lv_color_hex(UI_AMBER), 0);
        lv_obj_set_style_bg_opa(ui.lamp, LV_OPA_COVER, 0);
    }
    ui.root = ed_box(parent, 22, 60, 980, 528);
    lv_obj_add_event_cb(ui.root, destroyed, LV_EVENT_DELETE, NULL);
    ui.kpis[0] = ed_text(ui.root, "--", UI_TYPE_HERO, UI_TEXT, 0, -2, 75, 55);
    ed_text(ui.root, "VESSELS RECEIVED", UI_TYPE_BODY, UI_TEXT, 70, 21, 160, 27);
    const char *captions[] = {"Moving", "Anchored", "Moored", "Unknown"};
    const uint32_t accents[] = {UI_MINT, UI_AMBER, 0xBDA3D0, UI_MUTED};
    const int x[] = {245, 369, 511, 644};
    for (unsigned i = 0; i < 4; i++) {
        editorial_rule(ui.root, x[i] - 17, 2, 1, 40);
        ui.kpis[i + 1] = ed_text(ui.root, "--", UI_TYPE_PAGE, accents[i], x[i] + 7, -2, 105, 37);
        ed_center(ui.kpis[i + 1]);
        ed_center(ed_text(ui.root, captions[i], UI_TYPE_BODY, UI_MUTED, x[i], 32, 120, 24));
    }
    editorial_rule(ui.root, 775, 2, 1, 40);
    ed_text(ui.root, "Partial coverage", UI_TYPE_BODY, UI_MUTED, 812, 13, 168, 30);
    editorial_rule(ui.root, 0, 56, 980, 1);
    ed_text(ui.root, "Great Lakes", UI_TYPE_SECTION, UI_TEXT, 2, 69, 300, 34);
    ui.zoom_label = ed_text(ui.root, "1x / drag to pan", UI_TYPE_SMALL, UI_MUTED, 308, 77, 150, 22);
    const char *buttons[] = {"+", "−", "Reset"};
    int steps[] = {1, -1, 0};
    for (unsigned i = 0; i < 3; i++)
        ed_button(ui.root, buttons[i], 494 + i * 49, 61, i == 2 ? 64 : 46, 44, zoom,
                  (void *)(intptr_t)steps[i]);
    ui.map = ed_box(ui.root, 0, 107, 638, 265);
    lv_obj_add_flag(ui.map, LV_OBJ_FLAG_CLICKABLE);
    maritime_viewport_init(&ui.viewport, 638, 265);
    /* Fill the regional area without stretching Mercator axes. Extra extent is clipped. */
    ui.viewport.scale256 = (int)lround(ui.viewport.scale256 * 1.20);
    ui.image = lv_image_create(ui.map);
    lv_image_set_src(ui.image, &great_lakes_overview);
    lv_obj_clear_flag(ui.image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *detail = ed_box(ui.map, 0, 0, 638, 265);
    ui.sharp = sharp_map_attach(detail, SHARP_LAKES, 638, 265, LV_EVENT_DRAW_MAIN);
    sharp_map_lake_overview_palette(ui.sharp);
    sharp_map_fallback(ui.sharp, ui.image);
    for (unsigned j = 0; j < 12; j++) {
        ui.map_labels[j] =
            ed_text(ui.map, overview_places[j].text, j < 5 ? UI_TYPE_BODY : UI_TYPE_SMALL,
                    j < 5 ? UI_TEXT : UI_MUTED, 0, 0, overview_places[j].width, 25);
        ed_center(ui.map_labels[j]);
        if(j==5||j==6)lv_obj_set_style_text_letter_space(ui.map_labels[j],2,0);
        lv_obj_add_flag(ui.map_labels[j], LV_OBJ_FLAG_HIDDEN);
        if (j < 5) {
            lv_obj_add_event_cb(ui.map_labels[j], lake_detail, LV_EVENT_SHORT_CLICKED,
                                (void *)(uintptr_t)j);
            ui.lakes[j] = ui.map_labels[j];
        }
    }
    for (unsigned i = 0; i < 40; i++) {
        ui.markers[i] = ed_box(ui.map, 0, 0, 12, 12);
        lv_obj_add_flag(ui.markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(ui.markers[i], glyph, LV_EVENT_DRAW_MAIN, (void *)(uintptr_t)i);
    }
    ui.callout = ed_text(ui.map, "", UI_TYPE_SMALL, UI_TEXT, 0, 0, 165, 23);
    lv_obj_set_style_bg_color(ui.callout, lv_color_hex(UI_PAGE_SURFACE), 0);
    lv_obj_set_style_bg_opa(ui.callout, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ui.callout, lv_color_hex(UI_TEXT), 0);
    lv_obj_set_style_border_width(ui.callout, 1, 0);
    lv_obj_set_style_pad_left(ui.callout, 4, 0);
    lv_obj_add_flag(ui.callout, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(ui.map, map_pointer, LV_EVENT_ALL, NULL);
    const char *legend[] = {"Moving", "Anchored", "Moored", "Unknown"};
    for (unsigned i = 0; i < 4; i++) {
        lv_obj_t *icon = ed_box(ui.root, 58 + i * 148, 386, 14, 14);
        lv_obj_add_event_cb(icon, legend_draw, LV_EVENT_DRAW_MAIN, (void *)(uintptr_t)i);
        ed_text(ui.root, legend[i], UI_TYPE_BODY, UI_TEXT, 84 + i * 148, 381, 112, 27);
    }
    editorial_rule(ui.root, 656, 72, 1, 332);
    ui.featured = ed_box(ui.root, 680, 69, 300, 230);
    bind(ui.featured, featured_detail, 0);
    ed_text(ui.featured, "Selected vessel", UI_TYPE_SECTION, UI_TEXT, 0, 0, 300, 34);
    ui.feature_art = ed_box(ui.featured, 0, 34, 300, 78);
    ui.feature_name =
        ed_text(ui.featured, "No recent contact", UI_TYPE_SECTION, UI_TEXT, 0, 113, 300, 34);
    ui.feature_type = ed_text(ui.featured, "", UI_TYPE_BODY, UI_MUTED, 0, 145, 300, 26);
    ui.feature_speed = ed_text(ui.featured, "-- kn", UI_TYPE_PAGE, UI_AMBER, 0, 163, 148, 38);
    ui.feature_course = ed_text(ui.featured, "--°", UI_TYPE_PAGE, UI_TEXT, 168, 163, 132, 38);
    editorial_rule(ui.featured, 156, 164, 1, 37);
    ed_text(ui.featured, "SPEED", UI_TYPE_BODY, UI_MUTED, 0, 195, 148, 24);
    ed_text(ui.featured, "COURSE", UI_TYPE_BODY, UI_MUTED, 168, 195, 132, 24);
    ui.feature_age = ed_text(ui.root, "", UI_TYPE_BODY, UI_MUTED, 680, 289, 300, 27);
    editorial_rule(ui.root, 680, 318, 300, 1);
    lv_obj_t *conditions = ed_box(ui.root, 680, 329, 300, 81);
    bind(conditions, conditions_detail, 0);
    ed_text(conditions, "Lake conditions", UI_TYPE_SECTION, UI_TEXT, 0, 0, 300, 32);
    ui.conditions =
        ed_text(conditions, "Waiting for stations", UI_TYPE_BODY, UI_MUTED, 0, 31, 300, 48);
    editorial_rule(ui.root, 0, 418, 980, 1);
    const char *water_titles[] = {"Soo Locks", "Welland Canal", "Detroit River", "St. Clair River",
                                  "St. Lawrence"};
    for (unsigned i = 0; i < 5; i++) {
        lv_obj_t *b = ed_box(ui.root, i * 199, 425, 184, 55);
        bind(b, water_detail, i);
        ed_text(b, water_titles[i], UI_TYPE_SECTION, UI_TEXT, 8, 0, 178, 31);
        ui.waters[i] = ed_text(b, "Waterway details", UI_TYPE_BODY, UI_MUTED, 8, 31, 176, 24);
        if (i)
            editorial_rule(ui.root, i * 199 - 7, 431, 1, 43);
    }
    editorial_rule(ui.root, 0, 492, 980, 1);
    ui.footer =
        ed_text(ui.root, "AIS sample · Coverage varies", UI_TYPE_BODY, UI_MUTED, 0, 501, 610, 24);
    ui.receipt =
        ed_text(ui.root, "Latest receipt · Unknown", UI_TYPE_BODY, UI_MUTED, 635, 501, 345, 24);
    lv_obj_set_style_text_align(ui.receipt, LV_TEXT_ALIGN_RIGHT, 0);
    render_map();
}
static void feature_update(void) {
    size_t chosen = 0;
    for (size_t i = 0; i < ui.count; i++)
        if (ui.snapshot.vessels[ui.visible[i]].mmsi == ui.selected)
            chosen = i;
    if (!ui.count) {
        ui.selected = 0;
        lv_obj_set_user_data(ui.featured, NULL);
        set(ui.feature_name, "No recent contact");
        set(ui.feature_type, "Waiting for AIS");
        set(ui.feature_speed, "-- kn");
        set(ui.feature_course, "--°");
        set(ui.feature_age, "");
        lv_obj_add_flag(ui.feature_art, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const maritime_vessel_t *v = &ui.snapshot.vessels[ui.visible[chosen]];
    ui.selected = v->mmsi;
    vessel_art_class_t family = vessel_art_classify(v->ship_type, v->length_m);
    if (!ui.feature_image || family != ui.feature_family) {
        lv_obj_clean(ui.feature_art);
        app_graphic_t art = app_graphic_vessel(family);
        if (family == VESSEL_ART_CARGO)
            art = (app_graphic_t){&maritime_overview_cargo, 540, 130, "Generic cargo illustration",
                                  540 * 130 * 4};
        ui.feature_image = app_graphic_place(ui.feature_art, &art, 0, -10, 300, 100);
        ui.feature_family = family;
    }
    lv_obj_set_user_data(ui.featured, (void *)(uintptr_t)v->mmsi);
    set(ui.feature_name, v->name[0] ? v->name : "Unnamed contact");
    ed_fit_label(ui.feature_name, UI_TYPE_SECTION);
    char text[128];
    unsigned mid = v->mmsi / 1000000;
    const char *country = mid == 316                 ? "Canada"
                          : mid >= 366 && mid <= 369 ? "United States"
                          : mid == 338               ? "United States"
                                                     : NULL;
    snprintf(text, sizeof(text), "%s%s%s",
             (const char *[]){
                 "Freighter", "Cargo", "Tanker", "Tug / workboat", "Passenger / ferry",
                 "Sail / pleasure",
                 "Unspecified vessel"}[family <= VESSEL_ART_UNKNOWN ? family : VESSEL_ART_UNKNOWN],
             country ? " · " : "", country ? country : "");
    set(ui.feature_type, text);
    ed_fit_label(ui.feature_type, UI_TYPE_BODY);
    if (isfinite(v->speed_knots) && v->speed_knots >= 0 && v->speed_knots < 102.3f)
        snprintf(text, sizeof(text), "%.1f kn", v->speed_knots);
    else
        snprintf(text, sizeof(text), "SOG --");
    set(ui.feature_speed, text);
    if (isfinite(v->course) && v->course >= 0 && v->course < 360)
        snprintf(text, sizeof(text), "%03.0f°", v->course);
    else
        snprintf(text, sizeof(text), "COURSE --");
    set(ui.feature_course, text);
    snprintf(text, sizeof(text), "Received %lld s ago", age(v->position_received_at_utc));
    set(ui.feature_age, text);
    lv_obj_remove_flag(ui.feature_art, LV_OBJ_FLAG_HIDDEN);
}
void maritime_live_update(const maritime_result_t *result, int64_t now) {
    if (!ui_storage || !ui.root || !result)
        return;
    for (lv_indev_t *input = lv_indev_get_next(NULL); input; input = lv_indev_get_next(input))
        if (lv_indev_get_state(input) == LV_INDEV_STATE_PRESSED)
            return;
    if (ui.rendered && now >= ui.rendered && now - ui.rendered < 5)
        return;
    ui.rendered = now;
    ui.now = now;
    ui.status = result->status;
    ui.snapshot = result->snapshot;
    ui.count = 0;
    ui.current = result->status == MARITIME_CURRENT && result->snapshot.provider_connected &&
                 recent(result->snapshot.generated_at_utc, 30);
    unsigned counts[4] = {0};
    int64_t newest = 0;
    for (size_t i = 0; i < ui.snapshot.vessel_count && i < MARITIME_MAX_VESSELS; i++)
        if (vessel_visible(&ui.snapshot.vessels[i])) {
            const maritime_vessel_t *v = &ui.snapshot.vessels[i];
            ui.visible[ui.count++] = i;
            counts[motion(v)]++;
            if (v->position_received_at_utc > newest)
                newest = v->position_received_at_utc;
        }
    char s[180];
    const char *state = ui.now <= 1704067200           ? "CLOCK NOT SET"
                        : ui.snapshot.ais_key_required ? "AIS KEY REQUIRED / SETTINGS"
                        : ui.current
                            ? (recent(newest, 300) ? "AIS receiving" : "AIS · No fresh positions")
                            : "AIS · Offline / stale";
    if (ui.lamp)
        lv_obj_set_style_bg_color(
            ui.lamp, lv_color_hex(ui.current && recent(newest, 300) ? UI_MINT : UI_AMBER), 0);
    if (ui.source) {
        snprintf(s, sizeof(s), "%s", state);
        set(ui.source, s);
        ed_fit_label(ui.source, UI_TYPE_BODY);
        if (ui.lamp) {
            lv_point_t sz;
            lv_text_get_size(&sz, s, lv_obj_get_style_text_font(ui.source, 0), 0, 0, LV_COORD_MAX,
                             LV_TEXT_FLAG_NONE);
            lv_obj_set_x(ui.lamp, 950 - sz.x - 18);
        }
        lv_obj_set_style_text_color(
            ui.source, lv_color_hex(ui.current && recent(newest, 300) ? UI_MINT : UI_AMBER), 0);
    }
    for (unsigned i = 0; i < 5; i++) {
        snprintf(s, sizeof(s), "%u", i == 0 ? (unsigned)ui.count : counts[i - 1]);
        set(ui.kpis[i], ui.now > 1704067200 ? s : "--");
    }
    feature_update();
    render_map();
    unsigned gauges = 0;
    for (unsigned i = 0; i < 5; i++)
        gauges += gauge_current((int)i);
    snprintf(s, sizeof(s), "NOAA · %u / 5 current stations\nWind / waves unavailable", gauges);
    set(ui.conditions, s);
    snprintf(s, sizeof(s), "%u DISPLAYED / %s", (unsigned)ui.count,
             ui.current && recent(newest, 300) ? "RECEIVED AIS SAMPLE"
                                               : "NO FRESH AIS / CHECK AGE");
    set(ui.footer, s);
    if (newest)
        snprintf(s, sizeof(s), "Latest receipt · %lld s ago", age(newest));
    else
        snprintf(s, sizeof(s), "Latest receipt · Unknown");
    set(ui.receipt, s);
}

lv_obj_t *maritime_live_header(lv_obj_t *parent, lv_event_cb_t menu, bool wifi_ready) {
    (void)wifi_ready;
    ed_page(parent);
    ed_header_exact(parent, "Maritime", menu, NULL);
    lv_obj_t *status = ed_text(parent, "AIS · Waiting", UI_TYPE_BODY, UI_MUTED, 756, 14, 194, 28);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_RIGHT, 0);
    return status;
}
