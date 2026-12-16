#include "aircraft_history.h"
#include "aircraft_track_panel.h"

#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t pixels[1024 * 600];
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) {
    unsigned w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++)
        memcpy(pixels + y * 1024 + a->x1, p + (y - a->y1) * w * 4, w * 4);
    lv_display_flush_ready(d);
}
static lv_obj_t *text(lv_obj_t *o, const char *s) {
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), s))
        return o;
    for (unsigned i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *t = text(lv_obj_get_child(o, i), s);
        if (t)
            return t;
    }
    return NULL;
}
static void shot(const char *dir, const char *name) {
    lv_obj_update_layout(lv_layer_top());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(NULL);
    uint8_t *rgba = malloc(sizeof(pixels));
    for (unsigned i = 0; i < 1024 * 600; i++) {
        uint8_t *s = (uint8_t *)&pixels[i];
        rgba[4 * i] = s[2];
        rgba[4 * i + 1] = s[1];
        rgba[4 * i + 2] = s[0];
        rgba[4 * i + 3] = 255;
    }
    unsigned char *png;
    size_t n;
    assert(!lodepng_encode32(&png, &n, rgba, 1024, 600));
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(png, 1, n, f) == n);
    fclose(f);
    free(png);
    free(rgba);
}
size_t aircraft_service_copy_track(const char *h, aircraft_track_point_t *p, size_t n) {
    (void)h;
    (void)p;
    (void)n;
    return 0;
}
bool aircraft_service_copy_latest(aircraft_result_t *r) {
    (void)r;
    return false;
}
bool aircraft_service_copy_lookup(aircraft_lookup_result_t *r) {
    (void)r;
    return false;
}
bool aircraft_history_copy(aircraft_history_result_t *r) {
    (void)r;
    return false;
}
static void action(lv_event_t *e) { (void)e; }
int main(int argc, char **argv) {
    assert(argc == 2);
    lv_init();
    lv_display_t *d = lv_display_create(1024, 600);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_ARGB8888);
    static uint32_t buf[1024 * 80];
    lv_display_set_buffers(d, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    aircraft_target_t t = {.hex = "ABC123",
                           .callsign = "DAL1427",
                           .registration = "N123AB",
                           .type = "A320",
                           .altitude_feet = 7200,
                           .ground_speed_knots = 248,
                           .track_degrees = 70,
                           .vertical_rate_fpm = 640,
                           .position_valid = true,
                           .altitude_valid = true,
                           .speed_valid = true,
                           .course_valid = true,
                           .vertical_rate_valid = true};
    aircraft_track_point_t p[19];
    for (unsigned i = 0; i < 19; i++)
        p[i] = (aircraft_track_point_t){.latitude = 42.70 + i * .006,
                                        .longitude = -83.60 + i * .009,
                                        .altitude_feet = 1000 + i * 350,
                                        .speed_knots = 220 + i,
                                        .timestamp_utc = 1796831000 + i * 60 + (i >= 10 ? 300 : 0)};
    aircraft_track_geometry_t g;
    aircraft_track_geometry(p, 19, 0, &g);
    assert(!g.join[10] && g.join[11]);
    for (unsigned i = 0; i < 19; i++)
        assert(g.inside[i]);
    double dx = (p[1].longitude - p[0].longitude) * 60 * g.cos_lat / g.nm_per_pixel;
    assert(fabs((g.xy[1].x - g.xy[0].x) - dx) < 1.1);
    aircraft_track_point_t dateline[2] = {
        {.latitude = -30, .longitude = 179.99, .timestamp_utc = 1796831000},
        {.latitude = -30.01, .longitude = -179.99, .timestamp_utc = 1796831060}};
    aircraft_track_geometry(dateline, 2, 0, &g);
    assert(g.inside[0] && g.inside[1] && g.nm_per_pixel < .01);
    aircraft_track_panel_create(&t, p, 19, 42.72, -83.45, action, action, action, action);
    shot(argv[1], "aircraft-track");
    lv_obj_t *button = lv_obj_get_parent(text(lv_screen_active(), "5 NM"));
    unsigned children = lv_obj_get_child_count(lv_screen_active());
    lv_obj_send_event(button, LV_EVENT_SHORT_CLICKED, NULL);
    assert(lv_obj_has_state(button, LV_STATE_CHECKED));
    shot(argv[1], "aircraft-track-5nm");
    p[18].latitude += .001;
    aircraft_track_panel_update(&t, p, 19);
    assert(children == lv_obj_get_child_count(lv_screen_active()));
    lv_obj_clean(lv_screen_active());
    aircraft_track_panel_create(&t, NULL, 0, 42, -83, action, action, action, action);
    shot(argv[1], "aircraft-track-empty");
    lv_obj_clean(lv_screen_active());
    puts("Track passed: equal-distance geometry, dateline, southern coordinates, real-time gap, "
         "stable tree, zoom and empty state");
    return 0;
}
