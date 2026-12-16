#include "park_us_map.h"
#include "park_us_outline.inc"
#include "ui_theme.h"
#include <math.h>
bool park_us_contains(double lat, double lon) {
    return isfinite(lat) && isfinite(lon) && lat >= 24 && lat <= 50 && lon >= -125 && lon <= -66;
}
void park_us_project(double lat, double lon, int w, int h, int *x, int *y) {
    double scale = fmin((w - 1) / 59., (h - 1) / 26.);
    *x = lround(((w - 1) - 59 * scale) / 2 + (lon + 125) * scale);
    *y = lround(((h - 1) - 26 * scale) / 2 + (50 - lat) * scale);
}
static void draw(lv_event_t *e) {
    lv_obj_t *o = lv_event_get_target_obj(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    int w = lv_obj_get_width(o) - 1, h = lv_obj_get_height(o) - 1;
    double scale = fmin(w / 59., h / 26.), ox = (w - 59 * scale) / 2, oy = (h - 26 * scale) / 2;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(UI_MUTED);
    line.width = 1;
    bool previous = false;
    int x = 0, y = 0;
    for (unsigned i = 0; i < sizeof(park_us_outline) / sizeof(*park_us_outline); i++) {
        const int16_t *p = park_us_outline[i];
        if (p[0] < 0) {
            previous = false;
            continue;
        }
        int nx = a.x1 + lround(ox + p[0] * 59 * scale / 10000),
            ny = a.y1 + lround(oy + p[1] * 26 * scale / 10000);
        if (previous) {
            line.p1 = (lv_point_precise_t){x, y};
            line.p2 = (lv_point_precise_t){nx, ny};
            lv_draw_line(lv_event_get_layer(e), &line);
        }
        x = nx;
        y = ny;
        previous = true;
    }
}
void park_us_map(lv_obj_t *p, int w, int h) {
    lv_obj_set_size(p, w, h);
    lv_obj_add_event_cb(p, draw, LV_EVENT_DRAW_MAIN, NULL);
}
