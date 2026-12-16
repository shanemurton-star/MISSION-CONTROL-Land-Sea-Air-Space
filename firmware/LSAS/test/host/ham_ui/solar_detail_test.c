#include "solar_detail.h"
#include "solar_observations.h"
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
static void model(void) {
    sh_archive_t *a = calloc(1, sizeof(*a));
    sh_view_t *v = calloc(1, sizeof(*v));
    assert(a && v);
    sh_init(a);
    int64_t now = solar_parse_utc("2026-12-09T16:00:00Z");
    assert(now == 1796832000);
    assert(!solar_parse_utc("2026-02-30T00:00:00Z"));
    assert(!solar_parse_utc("2026-12-09T16:00:00+01:00"));
    assert(now == solar_parse_utc("2026-12-09 16:00:00.000"));
    sh_record_t r = {.metric = 1,
                     .source = 1,
                     .quality = SH_ESTIMATE,
                     .observed_utc = now - 7200,
                     .retrieved_utc = now,
                     .interval_seconds = 10800,
                     .value = 3};
    assert(sh_offer(a, &r, now));
    r.retrieved_utc++;
    assert(!sh_offer(a, &r, now));
    r.value = 4;
    assert(sh_offer(a, &r, now) && a->count == 1);
    r.metric = 3;
    r.value = NAN;
    strcpy(r.category, "C1.2");
    assert(sh_offer(a, &r, now));
    r.retrieved_utc++;
    assert(!sh_offer(a, &r, now));
    r.observed_utc = now - 8 * 86400;
    assert(!sh_offer(a, &r, now));
    sh_query(a, 1, 7, now, v);
    assert(v->count == 1 && v->latest == 4);
    sh_query(a, 3, 7, now, v);
    assert(v->count == 1 && !strcmp(v->latest_category, "C1.2"));
    sh_query(a, 1, 7, 0, v);
    assert(!v->clock_valid && !v->count);
    sh_prune(a, now - 3600);
    assert(a->count == 2);
    sh_prune(a, now + 8 * 86400);
    assert(!a->count);
    assert(solar_xray_valid("C1.2") && solar_xray_valid("X9.9") && !solar_xray_valid("Unknown") &&
           !solar_xray_valid("BNaN") && !solar_xray_valid(""));
    cJSON *rows =
        cJSON_Parse("[{\"time_tag\":\"2026-12-09T15:00:00Z\",\"Kp\":\"3.3\",\"a_running\":11},{"
                    "\"time_tag\":\"2026-12-09T15:00:00Z\",\"Kp\":null,\"a_running\":-1}]");
    sh_record_t records[4];
    unsigned n = solar_kp_records(rows, now, records, 4);
    assert(n == 2 && records[0].metric == 1 && records[0].interval_seconds == 10800 &&
           records[0].retrieved_utc == now && records[0].observed_utc == now - 3600 &&
           records[1].metric == 2);
    cJSON_Delete(rows);
    printf("Solar model: timestamp validation, interval revisions, categorical dedup, missing "
           "clock and seven-day expiry passed; archive=%zu view=%zu bytes\n",
           sizeof(*a), sizeof(*v));
    free(a);
    free(v);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    model();
    lv_init();
    lv_display_t *d = lv_display_create(1024, 600);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_ARGB8888);
    static uint32_t buf[1024 * 80];
    lv_display_set_buffers(d, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    sh_archive_t *a = calloc(1, sizeof(*a));
    sh_view_t *v = calloc(1, sizeof(*v));
    sh_init(a);
    int64_t now = solar_parse_utc("2026-12-09T16:00:00Z");
    for (unsigned m = 0; m < 9; m++)
        for (unsigned i = 0; i < 56; i++) {
            if (i % 9 == 4)
                continue;
            sh_record_t r = {.observed_utc = now - (55 - i) * 10800,
                             .retrieved_utc = now - (55 - i) * 10800 + 300,
                             .interval_seconds = m == 1 ? 10800 : 0,
                             .metric = m,
                             .source = 1,
                             .quality = m == 1 || m == 2 ? SH_ESTIMATE : SH_OBSERVATION,
                             .value = m == 0   ? 120 + i % 20
                                      : m == 1 ? 1.3f + (i % 10) * .6f
                                      : m == 2 ? 8 + i % 5
                                      : m == 4 ? 350 + i % 15 * 10
                                      : m == 5 ? 4 + i % 8 * .7f
                                      : m >= 6 ? i % 3
                                               : NAN};
            if (m == 3)
                snprintf(r.category, sizeof(r.category), "%c%.1f", "BCM"[i % 3], 1.f + i % 6 * .4f);
            assert(sh_offer(a, &r, now));
        }
    for (unsigned m = 0; m < 9; m++) {
        sh_query(a, m, 7, now, v);
        v->sd_available = true;
        solar_detail_show(m, NULL, v, NULL, NULL);
        assert(text(lv_layer_top(), "What it means"));
        char name[64];
        snprintf(name, sizeof(name), "solar-detail-%u", m);
        shot(argv[1], name);
        if (m == 1) {
            lv_obj_t *button = lv_obj_get_parent(text(lv_layer_top(), "24H"));
            lv_obj_send_event(button, LV_EVENT_SHORT_CLICKED, NULL);
            assert(lv_obj_has_state(button, LV_STATE_CHECKED));
            sh_query(a, 1, 1, now, v);
            v->sd_available = true;
            solar_detail_update(v);
            assert(text(lv_layer_top(), "24-hour history"));
            shot(argv[1], "solar-detail-24h");
            v->metric = 0;
            solar_detail_update(v);
            assert(text(lv_layer_top(), "24-hour history"));
            v->metric = 1;
            button = lv_obj_get_parent(text(lv_layer_top(), "7D"));
            lv_obj_send_event(button, LV_EVENT_SHORT_CLICKED, NULL);
            solar_detail_update(v);
            assert(text(lv_layer_top(), "Loading 7-day history…"));
            sh_query(a, 1, 7, now, v);
            v->sd_available = true;
            solar_detail_update(v);
            assert(text(lv_layer_top(), "7-day history"));
        }
        lv_obj_t *t = text(lv_layer_top(), "What it means");
        lv_obj_t *scroll = lv_obj_get_parent(t);
        assert(lv_obj_has_flag(scroll, LV_OBJ_FLAG_SCROLLABLE) &&
               lv_obj_has_flag(scroll, LV_OBJ_FLAG_CLICKABLE));
        lv_obj_scroll_to_y(scroll, 220, LV_ANIM_OFF);
        lv_obj_update_layout(scroll);
        assert(lv_obj_get_scroll_y(scroll) > 0);
        lv_obj_clean(lv_layer_top());
    }
    sh_query(a, 1, 1, now, v);
    v->count = 0;
    v->latest = v->high = v->low = NAN;
    strcpy(v->message, "SD unavailable / this session only; retained values remain in RAM");
    solar_detail_show(1, NULL, v, NULL, NULL);
    shot(argv[1], "solar-detail-empty");
    lv_obj_clean(lv_layer_top());
    free(a);
    free(v);
    puts("Nine actual native detail screens, independent explanation scroll and empty state "
         "rendered");
    return 0;
}
