#include "aircraft_track_panel.h"
#include "aircraft_history.h"
#include "aircraft_panel.h"
#include "editorial_widget_fonts.h"
#include "editorial_widgets.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define allocate(n) heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define allocate(n) calloc(1, n)
#endif
#define DEG .017453292519943295
static double delta(double lon, double origin) {
    double d = fmod(lon - origin + 540, 360) - 180;
    return d;
}
static bool valid(const aircraft_track_point_t *p) {
    return isfinite(p->latitude) && isfinite(p->longitude) && fabs(p->latitude) <= 90 &&
           fabs(p->longitude) <= 180;
}
void aircraft_track_geometry(const aircraft_track_point_t *p, size_t count, unsigned range,
                             aircraft_track_geometry_t *g) {
    memset(g, 0, sizeof(*g));
    count = count > AIRCRAFT_TRACK_POINTS ? AIRCRAFT_TRACK_POINTS : count;
    g->count = count;
    int last = -1;
    for (unsigned i = 0; i < count; i++)
        if (valid(&p[i]))
            last = i;
    if (last < 0)
        return;
    g->latitude = p[last].latitude;
    g->longitude = p[last].longitude;
    g->cos_lat = fmax(.01, cos(g->latitude * DEG));
    double minx = 0, maxx = 0, miny = 0, maxy = 0;
    for (unsigned i = 0; i < count; i++)
        if (valid(&p[i])) {
            double x = delta(p[i].longitude, g->longitude) * 60 * g->cos_lat,
                   y = (p[i].latitude - g->latitude) * 60;
            minx = fmin(minx, x);
            maxx = fmax(maxx, x);
            miny = fmin(miny, y);
            maxy = fmax(maxy, y);
        }
    if (range)
        g->nm_per_pixel = range / 560.;
    else {
        g->longitude += ((minx + maxx) / 2) / (60 * g->cos_lat);
        g->longitude = delta(g->longitude, 0);
        g->latitude += (miny + maxy) / 120;
        g->nm_per_pixel = fmax(.5 / 560, fmax((maxx - minx) / 560, (maxy - miny) / 230) * 1.24);
    }
    for (unsigned i = 0; i < count; i++) {
        if (!valid(&p[i]))
            continue;
        double x = 280 + delta(p[i].longitude, g->longitude) * 60 * g->cos_lat / g->nm_per_pixel,
               y = 115 - (p[i].latitude - g->latitude) * 60 / g->nm_per_pixel;
        g->xy[i] = (lv_point_t){(int)lround(fmax(-10000, fmin(10000, x))),
                                (int)lround(fmax(-10000, fmin(10000, y)))};
        g->inside[i] = x >= 0 && x <= 560 && y >= 0 && y <= 230;
        g->join[i] = i && valid(&p[i - 1]) && p[i].timestamp_utc >= 1704067200 &&
                     p[i - 1].timestamp_utc >= 1704067200 &&
                     p[i].timestamp_utc > p[i - 1].timestamp_utc &&
                     p[i].timestamp_utc - p[i - 1].timestamp_utc <= 180;
    }
}
typedef struct {
    lv_obj_t *root, *plot, *identity, *registration, *motion, *vector[4], *position, *received,
        *stats[2], *controls[4], *axes[4], *start, *latest, *empty, *scale, *plane, *home;
    lv_timer_t *timer;
    aircraft_target_t target;
    aircraft_track_point_t points[AIRCRAFT_TRACK_POINTS];
    unsigned count, range;
    double home_lat, home_lon;
    aircraft_track_geometry_t geometry;
    aircraft_result_t feed;
    aircraft_lookup_result_t lookup;
    aircraft_history_result_t history;
    bool plot_dirty;
    int64_t target_receipt;
} track_t;
static track_t *view;
static void set(lv_obj_t *o, const char *s) {
    if (strcmp(lv_label_get_text(o), s))
        lv_label_set_text(o, s);
}
bool aircraft_track_panel_target(aircraft_target_t *t) {
    if (!view || !t)
        return false;
    *t = view->target;
    return true;
}
static uint32_t altitude(float a) {
    if (!isfinite(a))
        return UI_MUTED;
    if (a < 1500)
        return 0xFFB84D;
    if (a < 5000)
        return 0x39D98A;
    if (a < 15000)
        return 0x67D7FF;
    return 0xB98CFF;
}
static void time_text(char *s, size_t n, int64_t at) {
    if (at < 1704067200) {
        snprintf(s, n, "Time unknown");
        return;
    }
    struct tm utc;
    time_t t = at;
    gmtime_r(&t, &utc);
    strftime(s, n, "%H:%M UTC", &utc);
}
static void draw(lv_event_t *e) {
    track_t *v = lv_event_get_user_data(e);
    lv_area_t a;
    lv_obj_get_coords(v->plot, &a);
    lv_layer_t *l = lv_event_get_layer(e);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 2;
    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init(&dot);
    dot.bg_opa = LV_OPA_COVER;
    dot.radius = LV_RADIUS_CIRCLE;
    for (unsigned i = 0; i < v->count; i++) {
        lv_point_t p = v->geometry.xy[i];
        if (!v->geometry.inside[i])
            continue;
        if (v->geometry.join[i] && v->geometry.inside[i - 1]) {
            lv_point_t q = v->geometry.xy[i - 1];
            line.p1 = (lv_point_precise_t){a.x1 + q.x, a.y1 + q.y};
            line.p2 = (lv_point_precise_t){a.x1 + p.x, a.y1 + p.y};
            line.color = lv_color_hex(altitude(v->points[i].altitude_feet));
            lv_draw_line(l, &line);
        }
        dot.bg_color = lv_color_hex(altitude(v->points[i].altitude_feet));
        lv_area_t area = {a.x1 + p.x - 3, a.y1 + p.y - 3, a.x1 + p.x + 3, a.y1 + p.y + 3};
        lv_draw_rect(l, &dot, &area);
    }
    if (v->geometry.nm_per_pixel > 0 && isfinite(v->home_lat) && isfinite(v->home_lon)) {
        double x = 280 + delta(v->home_lon, v->geometry.longitude) * 60 * v->geometry.cos_lat /
                             v->geometry.nm_per_pixel,
               y = 115 - (v->home_lat - v->geometry.latitude) * 60 / v->geometry.nm_per_pixel;
        if (x >= 0 && x <= 560 && y >= 0 && y <= 230) {
            dot.bg_opa = LV_OPA_TRANSP;
            dot.border_width = 2;
            dot.border_color = lv_color_hex(UI_AMBER);
            lv_area_t area = {a.x1 + x - 6, a.y1 + y - 6, a.x1 + x + 6, a.y1 + y + 6};
            lv_draw_rect(l, &dot, &area);
        }
    }
}
static void refresh(track_t *v) {
    aircraft_track_geometry(v->points, v->count, v->range, &v->geometry);
    char s[128];
    const aircraft_target_t *t = &v->target;
    set(v->identity, t->callsign[0] ? t->callsign : t->registration[0] ? t->registration : t->hex);
    snprintf(s, sizeof(s), "%s%s%s", t->registration, t->registration[0] && t->type[0] ? " · " : "",
             t->type);
    set(v->registration, s);
    ui_text_fit(v->identity, UI_TYPE_METRIC);
    ui_text_fit(v->registration, UI_TYPE_BODY);
    set(v->motion, t->on_ground                  ? "ON GROUND"
                   : !t->vertical_rate_valid     ? "MOTION UNKNOWN"
                   : t->vertical_rate_fpm > 100  ? "CLIMBING"
                   : t->vertical_rate_fpm < -100 ? "DESCENDING"
                                                 : "LEVEL");
    if (t->altitude_valid)
        snprintf(s, sizeof(s), "%.0f", t->altitude_feet);
    else
        strcpy(s, "--");
    set(v->vector[0], s);
    if (t->speed_valid)
        snprintf(s, sizeof(s), "%.0f", t->ground_speed_knots);
    else
        strcpy(s, "--");
    set(v->vector[1], s);
    if (t->course_valid)
        snprintf(s, sizeof(s), "%03.0f°", t->track_degrees);
    else
        strcpy(s, "--");
    set(v->vector[2], s);
    if (t->vertical_rate_valid)
        snprintf(s, sizeof(s), "%+ld", (long)t->vertical_rate_fpm);
    else
        strcpy(s, "--");
    set(v->vector[3], s);
    for (unsigned i = 0; i < 4; i++)
        ed_fit(v->vector[i]);
    if (v->count) {
        aircraft_track_point_t *p = &v->points[v->count - 1];
        snprintf(s, sizeof(s), "%.4f, %.4f", p->latitude, p->longitude);
        set(v->position, s);
        time_t now = time(NULL);
        int64_t age = now - p->timestamp_utc;
        if (p->timestamp_utc < 1704067200)
            strcpy(s, "Observation time unknown");
        else if (age < 0)
            strcpy(s, "Clock alignment pending");
        else if (age < 120)
            snprintf(s, sizeof(s), "Last observation · %lld s ago", age);
        else
            snprintf(s, sizeof(s), "Historical fix · %lld min ago", age / 60);
        set(v->received, s);
        int64_t span = p->timestamp_utc - v->points[0].timestamp_utc;
        if (v->points[0].timestamp_utc < 1704067200 || span < 0)
            strcpy(s, "--");
        else
            snprintf(s, sizeof(s), "%lld min", span / 60);
        set(v->stats[0], s);
        time_text(s, sizeof(s), v->points[0].timestamp_utc);
        set(v->start, s);
        time_text(s, sizeof(s), p->timestamp_utc);
        set(v->latest, s);
        lv_obj_set_pos(v->start, LV_CLAMP(0, v->geometry.xy[0].x + 8, 450),
                       LV_CLAMP(0, v->geometry.xy[0].y + 8, 205));
        lv_obj_set_pos(v->latest, LV_CLAMP(0, v->geometry.xy[v->count - 1].x - 55, 450),
                       LV_CLAMP(0, v->geometry.xy[v->count - 1].y - 30, 205));
        lv_obj_set_state(v->start, LV_STATE_DISABLED, !v->geometry.inside[0]);
        lv_obj_set_flag(v->start, LV_OBJ_FLAG_HIDDEN, !v->geometry.inside[0]);
        lv_obj_set_flag(v->latest, LV_OBJ_FLAG_HIDDEN, !v->geometry.inside[v->count - 1]);
    } else {
        set(v->position, "No retained position");
        set(v->received, "Waiting for a genuine observation");
        set(v->stats[0], "--");
        lv_obj_add_flag(v->start, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(v->latest, LV_OBJ_FLAG_HIDDEN);
    }
    snprintf(s, sizeof(s), "%u", v->count);
    set(v->stats[1], s);
    ed_fit(v->stats[0]);
    ed_fit(v->stats[1]);
    lv_obj_set_flag(v->empty, LV_OBJ_FLAG_HIDDEN, v->count > 0);
    if (v->count) {
        double lat = v->geometry.latitude, lon = v->geometry.longitude,
               nm = v->geometry.nm_per_pixel;
        snprintf(s, sizeof(s), "%.3f %c", fabs(lat + 115 * nm / 60),
                 lat + 115 * nm / 60 >= 0 ? 'N' : 'S');
        set(v->axes[0], s);
        snprintf(s, sizeof(s), "%.3f %c", fabs(lat - 115 * nm / 60),
                 lat - 115 * nm / 60 >= 0 ? 'N' : 'S');
        set(v->axes[1], s);
        double west = delta(lon - 280 * nm / (60 * v->geometry.cos_lat), 0),
               east = delta(lon + 280 * nm / (60 * v->geometry.cos_lat), 0);
        snprintf(s, sizeof(s), "%.3f %c", fabs(west), west >= 0 ? 'E' : 'W');
        set(v->axes[2], s);
        snprintf(s, sizeof(s), "%.3f %c", fabs(east), east >= 0 ? 'E' : 'W');
        set(v->axes[3], s);
    }
    snprintf(s, sizeof(s), "%s · Observed fixes only / no route prediction",
             v->range ? "Fixed NM scale" : "Auto scale");
    set(v->scale, s);
    for (unsigned i = 0; i < 4; i++)
        lv_obj_set_state(v->controls[i], LV_STATE_CHECKED,
                         v->range == (unsigned[]){0, 5, 15, 30}[i]);
    if (v->count) {
        unsigned last = v->count - 1;
        lv_obj_set_pos(v->plane, v->geometry.xy[last].x - 12, v->geometry.xy[last].y - 12);
        lv_obj_set_flag(v->plane, LV_OBJ_FLAG_HIDDEN, !v->geometry.inside[last]);
        lv_obj_set_style_transform_pivot_x(v->plane, 12, 0);
        lv_obj_set_style_transform_pivot_y(v->plane, 12, 0);
        lv_obj_set_style_transform_rotation(
            v->plane, v->target.course_valid ? (int)lround(v->target.track_degrees * 10) : 0, 0);
    } else
        lv_obj_add_flag(v->plane, LV_OBJ_FLAG_HIDDEN);
    if (v->geometry.nm_per_pixel > 0) {
        int x = 280 + delta(v->home_lon, v->geometry.longitude) * 60 * v->geometry.cos_lat /
                          v->geometry.nm_per_pixel,
            y = 115 - (v->home_lat - v->geometry.latitude) * 60 / v->geometry.nm_per_pixel;
        bool inside = x >= 0 && x <= 560 && y >= 0 && y <= 230;
        lv_obj_set_flag(v->home, LV_OBJ_FLAG_HIDDEN, !inside);
        if (inside)
            lv_obj_set_pos(v->home, LV_CLAMP(0, x - 25, 480), LV_CLAMP(0, y + 9, 207));
    } else
        lv_obj_add_flag(v->home, LV_OBJ_FLAG_HIDDEN);
    if (v->plot_dirty) {
        lv_obj_invalidate(v->plot);
        v->plot_dirty = false;
    }
}
static void zoom(lv_event_t *e) {
    track_t *v = lv_event_get_user_data(e);
    v->range = (unsigned)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    v->plot_dirty = true;
    refresh(v);
}
static void deleted(lv_event_t *e) {
    track_t *v = lv_event_get_user_data(e);
    if (v->timer)
        lv_timer_delete(v->timer);
    if (view == v)
        view = NULL;
    free(v);
}
static void poll(lv_timer_t *t) {
    track_t *v = lv_timer_get_user_data(t);
    aircraft_track_point_t points[AIRCRAFT_TRACK_POINTS];
    size_t n = aircraft_service_copy_track(v->target.hex, points, AIRCRAFT_TRACK_POINTS);
    if (!v->count && !n && aircraft_history_copy(&v->history) && !v->history.loading &&
        !v->history.year_archive && v->history.page == 0 &&
        !strcasecmp(v->history.hex, v->target.hex)) {
        for (unsigned i = v->history.count; i > 0; i--) {
            const ah_record_t *r = &v->history.rows[i - 1];
            if (!(r->flags & AH_POSITION))
                continue;
            points[n++] = (aircraft_track_point_t){
                .latitude = r->latitude,
                .longitude = r->longitude,
                .altitude_feet = r->flags & AH_ALTITUDE ? r->altitude : NAN,
                .speed_knots = r->flags & AH_SPEED ? r->speed : NAN,
                .timestamp_utc = r->observed_utc};
        }
    }
    for (unsigned i = 0; i < n; i++) {
        if (v->count && points[i].timestamp_utc <= v->points[v->count - 1].timestamp_utc)
            continue;
        if (v->count == AIRCRAFT_TRACK_POINTS) {
            memmove(v->points, v->points + 1, (AIRCRAFT_TRACK_POINTS - 1) * sizeof(*v->points));
            v->count--;
        }
        v->points[v->count++] = points[i];
        v->plot_dirty = true;
    }
    if (aircraft_service_copy_latest(&v->feed) && v->feed.status == AIRCRAFT_CURRENT &&
        v->feed.snapshot.fetched_at_utc >= v->target_receipt) {
        for (unsigned i = 0; i < v->feed.snapshot.target_count && i < AIRCRAFT_MAX_TARGETS; i++)
            if (!strcmp(v->feed.snapshot.targets[i].hex, v->target.hex)) {
                v->target = v->feed.snapshot.targets[i];
                v->target_receipt = v->feed.snapshot.fetched_at_utc;
                break;
            }
    }
    if (aircraft_service_copy_lookup(&v->lookup) && v->lookup.status == AIRCRAFT_LOOKUP_CURRENT &&
        !strcmp(v->lookup.target.hex, v->target.hex) &&
        v->lookup.fetched_at_utc > v->target_receipt) {
        v->target = v->lookup.target;
        v->target_receipt = v->lookup.fetched_at_utc;
    }
    refresh(v);
}
void aircraft_track_panel_update(const aircraft_target_t *t, const aircraft_track_point_t *p,
                                 size_t n) {
    if (!view || !t || strcmp(view->target.hex, t->hex))
        return;
    view->target = *t;
    n = n > AIRCRAFT_TRACK_POINTS ? AIRCRAFT_TRACK_POINTS : n;
    if (p && n) {
        memcpy(view->points, p, n * sizeof(*p));
        view->count = n;
        view->plot_dirty = true;
    }
    refresh(view);
}
void aircraft_track_panel_create(const aircraft_target_t *t, const aircraft_track_point_t *p,
                                 size_t n, double home_lat, double home_lon, lv_event_cb_t menu,
                                 lv_event_cb_t settings, lv_event_cb_t close,
                                 lv_event_cb_t profile) {
    track_t *v = allocate(sizeof(*v));
    if (!v)
        return;
    view = v;
    v->plot_dirty = true;
    v->target = *t;
    v->home_lat = home_lat;
    v->home_lon = home_lon;
    v->root = ed_box(lv_screen_active(), 0, 0, 1024, 600);
    ed_page(v->root);
    lv_obj_add_event_cb(v->root, deleted, LV_EVENT_DELETE, v);
    lv_obj_t *w = ed_header(v->root, "Aircraft Track", menu, settings);
    lv_obj_set_x(lv_obj_get_parent(w), 910);
    ed_icon_button(v->root, UI_ICON_CLOSE, 962, 5, close, NULL);
    v->identity = ed_text(v->root, "", UI_TYPE_HERO, UI_TEXT, 24, 56, 225, 43);
    lv_obj_set_style_text_font(v->identity, &ui_metric_font, 0);
    v->registration = ed_text(v->root, "", UI_TYPE_BODY, UI_MUTED, 25, 99, 224, 25);
    editorial_rule(v->root, 256, 61, 1, 49);
    v->motion = ed_text(v->root, "", UI_TYPE_SECTION, UI_MINT, 281, 73, 350, 35);
    const char *labels[] = {"AUTO", "5 NM", "15 NM", "30 NM"};
    for (unsigned i = 0; i < 4; i++) {
        v->controls[i] = ed_button(v->root, labels[i], 640 + i * 92, 68, 87, 44, zoom, v);
        ed_button_emphasis(v->controls[i]);
        lv_obj_set_user_data(v->controls[i], (void *)(uintptr_t)(unsigned[]){0, 5, 15, 30}[i]);
        lv_obj_set_style_bg_color(v->controls[i], lv_color_hex(UI_CONTROL_SURFACE), 0);
        lv_obj_set_style_bg_color(v->controls[i], lv_color_hex(UI_SELECTED_SURFACE),
                                  LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(v->controls[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(v->controls[i], 8, 0);
    }
    editorial_rule(v->root, 22, 124, 980, 1);
    ed_text(v->root, "Position history", UI_TYPE_PAGE, UI_TEXT, 24, 133, 620, 38);
    ed_text(v->root, "N", UI_TYPE_BODY, UI_TEXT, 620, 141, 30, 35);
    v->plot = ed_box(v->root, 90, 171, 560, 230);
    lv_obj_add_event_cb(v->plot, draw, LV_EVENT_DRAW_MAIN, v);
    for (unsigned i = 0; i < 5; i++)
        editorial_rule(v->plot, i * 140, 0, 1, 230);
    for (unsigned i = 0; i < 3; i++)
        editorial_rule(v->plot, 0, i * 114, 560, 1);
    v->start = ed_text(v->plot, "", UI_TYPE_SMALL, UI_TEXT, 0, 0, 110, 22);
    v->latest = ed_text(v->plot, "", UI_TYPE_SMALL, UI_TEXT, 0, 0, 110, 22);
    v->plane = ui_icon(v->plot, UI_ICON_AIRCRAFT, 0, 0, 24, UI_TEXT);
    v->home = ed_text(v->plot, "HOME", UI_TYPE_SMALL, UI_AMBER, 0, 0, 75, 22);
    v->empty = ed_text(v->plot, "No retained fixes yet", UI_TYPE_BODY, UI_MUTED, 80, 90, 400, 60);
    ed_center(v->empty);
    v->axes[0] = ed_text(v->root, "", UI_TYPE_SMALL, UI_MUTED, 22, 165, 67, 26);
    v->axes[1] = ed_text(v->root, "", UI_TYPE_SMALL, UI_MUTED, 22, 385, 67, 26);
    v->axes[2] = ed_text(v->root, "", UI_TYPE_SMALL, UI_MUTED, 90, 405, 150, 25);
    v->axes[3] = ed_text(v->root, "", UI_TYPE_SMALL, UI_MUTED, 500, 405, 150, 25);
    lv_obj_set_style_text_align(v->axes[3], LV_TEXT_ALIGN_RIGHT, 0);
    ed_text(v->root, "Lower altitude", UI_TYPE_SMALL, UI_MUTED, 90, 435, 112, 24);
    for (unsigned i = 0; i < 4; i++) {
        lv_obj_t *dot = ed_box(v->root, 212 + i * 24, 442, 8, 8);
        lv_obj_set_style_bg_color(
            dot, lv_color_hex(altitude((float[]){1000, 3000, 10000, 20000}[i])), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    }
    ed_text(v->root, "Higher altitude", UI_TYPE_SMALL, UI_MUTED, 324, 435, 130, 24);
    lv_obj_t *unknown = ed_box(v->root, 484, 442, 8, 8);
    lv_obj_set_style_bg_color(unknown, lv_color_hex(UI_MUTED), 0);
    lv_obj_set_style_bg_opa(unknown, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(unknown, LV_RADIUS_CIRCLE, 0);
    ed_text(v->root, "Unknown", UI_TYPE_SMALL, UI_MUTED, 500, 435, 136, 24);
    v->scale = ed_text(v->root, "", UI_TYPE_SMALL, UI_MUTED, 90, 460, 560, 25);
    editorial_rule(v->root, 674, 134, 1, 350);
    ed_text(v->root, "Flight vector", UI_TYPE_PAGE, UI_TEXT, 696, 133, 306, 38);
    const char *captions[] = {"ALTITUDE", "GROUNDSPEED", "COURSE", "VERTICAL RATE"};
    const char *units[] = {"ft", "kt", "", "ft/min"};
    for (unsigned i = 0; i < 4; i++) {
        ui_metric_t m = ed_metric(v->root, 696 + (i % 2) * 157, 174 + (i / 2) * 98, 149, 90,
                                  captions[i], "--", units[i], "", UI_AMBER, false);
        v->vector[i] = m.value;
        lv_obj_set_height(lv_obj_get_parent(m.value), 45);
        lv_obj_set_y(lv_obj_get_parent(m.value), 23);
        lv_obj_set_y(m.unit, 69);
        if (i % 2)
            editorial_rule(v->root, 846, 180 + (i / 2) * 98, 1, 78);
    }
    editorial_rule(v->root, 696, 267, 306, 1);
    editorial_rule(v->root, 696, 367, 306, 1);
    ed_text(v->root, "POSITION", UI_TYPE_BODY, UI_MUTED, 696, 375, 306, 26);
    v->position = ed_text(v->root, "", UI_TYPE_SECTION, UI_TEXT, 696, 402, 306, 40);
    editorial_rule(v->root, 696, 444, 306, 1);
    v->received = ed_text(v->root, "", UI_TYPE_BODY, UI_MUTED, 696, 452, 306, 30);
    editorial_rule(v->root, 22, 492, 980, 1);
    ui_metric_t m =
        ed_metric(v->root, 30, 503, 308, 63, "RECEIVED WINDOW", "--", "", "", UI_AMBER, true);
    v->stats[0] = m.value;
    lv_obj_set_height(lv_obj_get_parent(m.value), 43);
    ed_fit(m.value);
    m = ed_metric(v->root, 358, 503, 258, 63, "POSITION FIXES", "--", "", "", UI_AMBER, true);
    v->stats[1] = m.value;
    lv_obj_set_height(lv_obj_get_parent(m.value), 43);
    ed_fit(m.value);
    editorial_rule(v->root, 348, 506, 1, 57);
    editorial_rule(v->root, 626, 506, 1, 57);
    lv_obj_t *b = ed_button(v->root, "PROFILE & STATUS", 682, 509, 320, 48, profile, NULL);
    ed_button_emphasis(b);
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_CONTROL_SURFACE), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, 7, 0);
    editorial_rule(v->root, 22, 573, 980, 1);
    ed_text(v->root, "ADS-B observations · Geographic gaps remain gaps", UI_TYPE_SMALL, UI_MUTED,
            24, 578, 978, 22);
    aircraft_track_panel_update(t, p, n);
    v->timer = lv_timer_create(poll, 1000, v);
}
