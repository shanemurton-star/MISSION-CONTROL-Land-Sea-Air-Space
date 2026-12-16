#include "system_health.h"
#include "editorial_widgets.h"
#include "ui_delay_history.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include <stdio.h>
#include <string.h>
static lv_obj_t *label(lv_obj_t *p, const char *s, int x, int y, int w,
                       ui_type_role_t role, uint32_t color) {
  lv_obj_t *o = lv_label_create(p);
  lv_label_set_text(o, s);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_width(o, w);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(o, ui_type_font(role), 0);
  lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
  return o;
}
static void changed(lv_obj_t *o, const char *s) {
  if (strcmp(lv_label_get_text(o), s))
    lv_label_set_text(o, s);
}
static lv_obj_t *card(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  ui_theme_panel(o, 12);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
static void close_detail(lv_event_t *e) {
  lv_obj_delete(lv_event_get_user_data(e));
}
static void details(lv_event_t *e) {
  system_health_panel_t *v = lv_event_get_user_data(e);
  lv_obj_t *target = lv_event_get_target_obj(e);
  char t[1000];
  unsigned i;
  for (i = 0; i < HEALTH_SOURCES; i++)
    if (target == v->source[i])
      break;
  if (i < HEALTH_SOURCES)
    snprintf(t, sizeof(t), "%s / %s\n\n%s", v->snapshot.source[i].name,
             v->snapshot.source[i].state, v->snapshot.source[i].detail);
  else {
    snprintf(
        t, sizeof(t),
        "MEASURED DEVICE DIAGNOSTICS\n\nInternal: INTERNAL | 8BIT heap "
        "pool\nPSRAM: SPIRAM | 8BIT heap pool\nUsed = matching total "
        "minus free; physical RAM differs.\nLargest contiguous internal "
        "block: %lu KiB\nAllocator sum of heap minima: %lu KiB\nMaximum UI "
        "scheduling delay since boot: %lu ms\nNot a measurement of touch "
        "latency.\n\n%s\nNetwork owner: %s / %lu completed slots\nWi-Fi "
        "association does not confirm Internet access.",
        (unsigned long)(v->snapshot.largest / 1024),
        (unsigned long)(v->snapshot.min_internal / 1024),
        (unsigned long)v->snapshot.max_delay, v->snapshot.firmware,
        v->snapshot.owner, (unsigned long)v->snapshot.completed);
    size_t used = strlen(t);
    snprintf(t + used, sizeof(t) - used,
             "\n\nInternal: %llu / %llu bytes free\nPSRAM: %llu / %llu bytes "
             "free\nSD: %s / error 0x%x\nSD: %llu / %llu bytes free",
             (unsigned long long)v->snapshot.resource[0].free,
             (unsigned long long)v->snapshot.resource[0].total,
             (unsigned long long)v->snapshot.resource[1].free,
             (unsigned long long)v->snapshot.resource[1].total,
             v->snapshot.resource[2].valid ? "Mounted" : "Unavailable",
             v->snapshot.sd_error,
             (unsigned long long)v->snapshot.resource[2].free,
             (unsigned long long)v->snapshot.resource[2].total);
  }
  lv_obj_t *shade = lv_obj_create(lv_layer_top());
  lv_obj_set_size(shade, 1024, 600);
  lv_obj_set_style_bg_opa(shade, LV_OPA_80, 0);
  lv_obj_set_style_bg_color(shade, lv_color_black(), 0);
  lv_obj_t *box = card(shade, 130, 75, 764, 450);
  lv_obj_t *scroll = lv_obj_create(box);
  lv_obj_remove_style_all(scroll);
  lv_obj_set_pos(scroll, 24, 22);
  lv_obj_set_size(scroll, 710, 350);
  lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
  lv_obj_t *l = label(scroll, t, 0, 0, 690, UI_TYPE_BODY, UI_TEXT);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_t *b = lv_button_create(box);
  lv_obj_set_size(b, 140, 48);
  lv_obj_set_pos(b, 590, 388);
  ui_theme_control(b, 0);
  l = lv_label_create(b);
  lv_label_set_text(l, "CLOSE");
  lv_obj_center(l);
  lv_obj_add_event_cb(b, close_detail, LV_EVENT_CLICKED, shade);
}
static void spark(lv_event_t *e) {
  system_health_panel_t *v = lv_event_get_user_data(e);
  if (v->snapshot.samples < 2)
    return;
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target_obj(e), &a);
  uint32_t peak = 10;
  for (unsigned i = 0; i < v->snapshot.samples; i++)
    if (v->snapshot.trend[i] != UI_DELAY_MISSING && v->snapshot.trend[i] > peak)
      peak = v->snapshot.trend[i];
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.color = lv_color_hex(UI_MINT);
  d.width = 2;
  for (unsigned i = 1; i < v->snapshot.samples; i++) {
    if (v->snapshot.trend[i] == UI_DELAY_MISSING ||
        v->snapshot.trend[i - 1] == UI_DELAY_MISSING)
      continue;
    d.p1.x = a.x1 + (i - 1) * (a.x2 - a.x1) / 59;
    d.p2.x = a.x1 + i * (a.x2 - a.x1) / 59;
    d.p1.y = a.y2 - (uint64_t)v->snapshot.trend[i - 1] * (a.y2 - a.y1) / peak;
    d.p2.y = a.y2 - (uint64_t)v->snapshot.trend[i] * (a.y2 - a.y1) / peak;
    lv_draw_line(lv_event_get_layer(e), &d);
  }
}
void system_health_create(system_health_panel_t *v, lv_event_cb_t menu,
                          lv_event_cb_t wifi) {
  memset(v, 0, sizeof(*v));
  lv_obj_t *s = lv_screen_active();
  ed_page(s);
  ed_header(s, "System Health", menu, wifi);
  ed_text(s, "Resources", UI_TYPE_PAGE, UI_TEXT, 24, 64, 580, 35);
  editorial_rule(s, 618, 65, 1, 482);
  const char *names[] = {"Internal RAM", "PSRAM", "SD card"};
  for (unsigned i = 0; i < 3; i++) {
    lv_obj_t *p = ed_box(s, 22 + i * 193, 101, 190, 217);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(p, details, LV_EVENT_CLICKED, v);
    v->arc[i] = lv_arc_create(p);
    lv_obj_set_size(v->arc[i], 184, 184);
    lv_obj_set_pos(v->arc[i], 3, 1);
    lv_arc_set_bg_angles(v->arc[i], 180, 360);
    lv_arc_set_range(v->arc[i], 0, 100);
    lv_obj_remove_style(v->arc[i], NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_width(v->arc[i], 9, LV_PART_MAIN);
    lv_obj_set_style_arc_width(v->arc[i], 9, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(v->arc[i], lv_color_hex(UI_EDITORIAL_RULE),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_color(v->arc[i], lv_color_hex(UI_MINT),
                               LV_PART_INDICATOR);
    lv_obj_clear_flag(v->arc[i], LV_OBJ_FLAG_CLICKABLE);
    v->percent[i] = ed_text(p, "--", UI_TYPE_HERO, UI_TEXT, 0, 45, 190, 60);
    ed_center(v->percent[i]);
    ed_center(ed_text(p, "FREE", UI_TYPE_CAPTION, UI_MINT, 0, 106, 190, 22));
    ed_center(ed_text(p, names[i], UI_TYPE_SECTION, UI_TEXT, 0, 134, 190, 29));
    v->capacity[i] = ed_text(p, "Waiting for sample", UI_TYPE_BODY, UI_MUTED, 0,
                             166, 190, 25);
    ed_center(v->capacity[i]);
    v->total[i] = ed_text(p, "", UI_TYPE_SMALL, UI_MUTED, 0, 191, 190, 20);
    ed_center(v->total[i]);
  }
  ui_icon(s, UI_ICON_WIFI, 25, 324, 28, UI_MINT);
  v->network_state =
      ed_text(s, "Sampling…", UI_TYPE_BODY, UI_TEXT, 65, 323, 200, 28);
  v->network_rssi = ed_text(s, "--", UI_TYPE_BODY, UI_MUTED, 270, 323, 145, 28);
  v->utc = ed_text(s, "", UI_TYPE_SMALL, UI_MUTED, 440, 328, 162, 22);
  lv_obj_set_style_text_align(v->utc, LV_TEXT_ALIGN_RIGHT, 0);
  editorial_rule(s, 22, 360, 580, 1);
  const char *head[] = {"Uptime", "Largest block", "Max UI delay"};
  for (unsigned i = 0; i < 3; i++)
    ed_text(s, head[i], UI_TYPE_BODY, UI_MUTED, 25 + i * 193, 373, 186, 26);
  v->uptime = ed_text(s, "--", UI_TYPE_PAGE, UI_TEXT, 25, 404, 186, 42);
  v->largest = ed_text(s, "--", UI_TYPE_PAGE, UI_TEXT, 218, 404, 186, 42);
  v->delay = ed_text(s, "--", UI_TYPE_PAGE, UI_TEXT, 411, 404, 186, 42);
  v->network = ed_text(s, "", UI_TYPE_CAPTION, UI_MUTED, 25, 541, 390, 18);
  v->runtime = ed_text(s, "", UI_TYPE_CAPTION, UI_MUTED, 411, 541, 195, 18);
  ed_text(s, "UI scheduling delay · Recent 2 min", UI_TYPE_CAPTION, UI_MUTED,
          25, 465, 430, 24);
  v->trend_scale = ed_text(s, "", UI_TYPE_SMALL, UI_MUTED, 470, 465, 130, 24);
  lv_obj_set_style_text_align(v->trend_scale, LV_TEXT_ALIGN_RIGHT, 0);
  v->spark = ed_box(s, 25, 500, 577, 32);
  lv_obj_add_event_cb(v->spark, spark, LV_EVENT_DRAW_MAIN, v);
  ed_text(s, "Source health", UI_TYPE_PAGE, UI_TEXT, 642, 64, 360, 35);
  static const unsigned order[] = {0, 2, 1, 3, 4, 6, 7, 5, 8, 9, 10};
  for (unsigned rank = 0; rank < HEALTH_SOURCES; rank++) {
    unsigned i = order[rank];
    v->source[i] = ed_box(s, 642, 104 + rank * 40, 360, 40);
    lv_obj_add_flag(v->source[i], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(v->source[i], details, LV_EVENT_CLICKED, v);
    lv_obj_t *dot = ed_box(v->source[i], 1, 6, 12, 12);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    ed_text(v->source[i], "", UI_TYPE_BODY, UI_TEXT, 26, 0, 214, 24);
    lv_obj_t *st =
        ed_text(v->source[i], "", UI_TYPE_BODY, UI_MUTED, 248, 0, 112, 24);
    lv_obj_set_style_text_align(st, LV_TEXT_ALIGN_RIGHT, 0);
    ed_text(v->source[i], "", UI_TYPE_SMALL, UI_MUTED, 26, 23, 334, 17);
    editorial_rule(v->source[i], 0, 39, 360, 1);
  }
  editorial_rule(s, 22, 562, 980, 1);
  v->footer = ed_text(s, "Sampling diagnostics…", UI_TYPE_SMALL, UI_MUTED, 24,
                      574, 978, 22);
}
void system_health_update(system_health_panel_t *v,
                          const system_health_snapshot_t *s) {
  v->snapshot = *s;
  if (v->snapshot.samples > HEALTH_SAMPLES)
    v->snapshot.samples = HEALTH_SAMPLES;
  if (v->snapshot.samples > HEALTH_SAMPLES)
    v->snapshot.samples = HEALTH_SAMPLES;
  changed(v->utc, s->utc);
  char t[256];
  for (unsigned i = 0; i < 3; i++) {
    const health_resource_t *r = &s->resource[i];
    bool valid = r->valid && r->total && r->free <= r->total;
    unsigned used = valid ? (unsigned)(r->free * 100 / r->total) : 0;
    lv_arc_set_value(v->arc[i], used);
    snprintf(t, sizeof(t), valid ? "%u%%" : "N/A", used);
    changed(v->percent[i], t);
    lv_obj_set_style_arc_color(v->arc[i],
                               lv_color_hex(r->warning ? UI_AMBER : UI_MINT),
                               LV_PART_INDICATOR);
    const char *unit = i == 2 ? "GiB" : i == 0 ? "KiB" : "MiB";
    double scale = i == 2 ? 1073741824.0 : i == 0 ? 1024.0 : 1048576.0;
    if (valid)
      snprintf(t, sizeof(t), "%.1f %s free", r->free / scale, unit);
    else
      snprintf(t, sizeof(t), "Unavailable");
    changed(v->capacity[i], t);
    if (valid)
      snprintf(t, sizeof(t), "%.1f %s total", r->total / scale, unit);
    else
      snprintf(t, sizeof(t), "Tap for details");
    changed(v->total[i], t);
    lv_obj_set_style_arc_color(v->arc[i],
                               lv_color_hex(r->warning ? UI_AMBER
                                            : i == 1   ? UI_MINT
                                                       : UI_MINT),
                               LV_PART_INDICATOR);
  }
  ed_connectivity(s->wifi, NULL);
  changed(v->network_state, s->wifi ? "Wi-Fi associated" : "Wi-Fi offline");
  if (s->wifi)
    snprintf(t, sizeof(t), "%d dBm", s->rssi);
  else
    snprintf(t, sizeof(t), "--");
  changed(v->network_rssi, t);
  snprintf(t, sizeof(t), "Scheduler: %.20s · %lu waiting", s->owner,
           (unsigned long)s->waiters);
  changed(v->network, t);
  snprintf(t, sizeof(t), "%lu completed slots", (unsigned long)s->completed);
  changed(v->runtime, t);
  snprintf(t, sizeof(t), "%02lu:%02lu:%02lu",
           (unsigned long)(s->uptime_s / 3600),
           (unsigned long)(s->uptime_s / 60 % 60),
           (unsigned long)(s->uptime_s % 60));
  changed(v->uptime, t);
  snprintf(t, sizeof(t), "%lu KiB", (unsigned long)(s->largest / 1024));
  changed(v->largest, t);
  snprintf(t, sizeof(t), "%lu ms", (unsigned long)s->max_delay);
  changed(v->delay, t);
  for (unsigned i = 0; i < HEALTH_SOURCES; i++) {
    changed(lv_obj_get_child(v->source[i], 1), s->source[i].name);
    changed(lv_obj_get_child(v->source[i], 2), s->source[i].state);
    changed(lv_obj_get_child(v->source[i], 3), s->source[i].age);
    uint32_t color = s->source[i].warning ||
                             !strcmp(s->source[i].state, "Limited") ||
                             !strcmp(s->source[i].state, "Cached") ||
                             !strcmp(s->source[i].state, "Stale")
                         ? UI_AMBER
                     : !strcmp(s->source[i].state, "Current") ||
                             !strcmp(s->source[i].state, "Streaming")
                         ? UI_MINT
                         : UI_MUTED;
    lv_obj_set_style_bg_color(lv_obj_get_child(v->source[i], 0),
                              lv_color_hex(color), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(v->source[i], 2),
                                lv_color_hex(color), 0);
  }
  snprintf(t, sizeof(t), "%s   /   DIAGNOSTICS EVERY 2 SECONDS",
           s->warning[0] ? s->warning
                         : "Tap a resource or source for measured details");
  changed(v->footer, t);
  uint32_t peak = 10;
  for (unsigned i = 0; i < s->samples && i < HEALTH_SAMPLES; i++)
    if (s->trend[i] != UI_DELAY_MISSING && s->trend[i] > peak)
      peak = s->trend[i];
  snprintf(t, sizeof(t), "0-%lu ms", (unsigned long)peak);
  changed(v->trend_scale, t);
  lv_obj_invalidate(v->spark);
}
