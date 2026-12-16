#include "aprs_dossier.h"
#include "aprs_parser.h"
#include "editorial_widgets.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
typedef struct {
  pota_map_lease_t *lease;
  lv_image_dsc_t tiles[POTA_MAP_MAX_TILES];
  lv_point_precise_t points[APRS_TRACK_MAX];
  lv_obj_t *plot, *zoom_label;
  int zoom;
} map_context_t;
static void map_deleted(lv_event_t *e) {
  map_context_t *c = lv_event_get_user_data(e);
  for (unsigned i = 0; i < POTA_MAP_MAX_TILES; i++) {
    lv_image_cache_drop(&c->tiles[i]);
    lv_image_header_cache_drop(&c->tiles[i]);
  }
  pota_service_release_map(c->lease);
  lv_free(c);
}
static void map_zoom(lv_event_t *e) {
  map_context_t *c = lv_event_get_user_data(e);
  int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
  c->zoom = LV_CLAMP(1, c->zoom + delta, 4);
  int scale = 246 * c->zoom;
  lv_obj_set_style_transform_scale_x(c->plot, scale, 0);
  lv_obj_set_style_transform_scale_y(c->plot, scale, 0);
  lv_obj_set_pos(c->plot, (574 - 596 * scale / 256) / 2,
                 (354 - 368 * scale / 256) / 2);
  char text[16];
  snprintf(text, sizeof(text), "%dx", c->zoom);
  lv_label_set_text(c->zoom_label, text);
}
static void map_view(lv_obj_t *p, const aprs_station_t *station,
                     const pota_map_result_t *map, pota_map_lease_t *lease,
                     const aprs_track_t *track) {
  lv_obj_t *clip = ed_box(p, 24, 154, 574, 354);
  lv_obj_t *plot = ed_box(clip, 0, 0, 596, 368);
  lv_obj_set_style_transform_pivot_x(plot, 0, 0);
  lv_obj_set_style_transform_pivot_y(plot, 0, 0);
  lv_obj_set_style_transform_scale_x(plot, 246, 0);
  lv_obj_set_style_transform_scale_y(plot, 246, 0);
  if (!map || !lease || !map->ready) {
    ed_text(clip, "Regional map not ready", UI_TYPE_BODY, UI_MUTED, 18, 125,
            469, 48);
    return;
  }
  map_context_t *c = lv_malloc_zeroed(sizeof(*c));
  if (!c) {
    ed_text(clip, "Map waiting for memory", UI_TYPE_BODY, UI_MUTED, 18, 125,
            469, 48);
    return;
  }
  c->plot = plot;
  c->zoom = 1;
  c->lease = lease;
  pota_service_retain_map(lease);
  lv_obj_add_event_cb(plot, map_deleted, LV_EVENT_DELETE, c);
  for (unsigned i = 0; i < map->tile_count && i < POTA_MAP_MAX_TILES; i++) {
    if (!map->tiles[i].data || !map->tiles[i].size)
      continue;
    c->tiles[i] = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC,
                   .cf = map->rgb565 ? LV_COLOR_FORMAT_RGB565
                                     : LV_COLOR_FORMAT_RAW_ALPHA,
                   .w = 256,
                   .h = 256,
                   .stride = map->rgb565 ? 512 : 0},
        .data_size = map->tiles[i].size,
        .data = map->tiles[i].data};
    lv_obj_t *image = lv_image_create(plot);
    lv_image_set_src(image, &c->tiles[i]);
    lv_obj_set_pos(image, map->tiles[i].x, map->tiles[i].y);
  }
  bool previous = false;
  for (unsigned i = 0; track && i < track->count && i < APRS_TRACK_MAX; i++) {
    int16_t x, y;
    bool visible = pota_map_project(map, track->points[i].latitude,
                                    track->points[i].longitude, &x, &y) &&
                   x >= 0 && x < 596 && y >= 0 && y < 368;
    if (!visible) {
      previous = false;
      continue;
    }
    c->points[i] = (lv_point_precise_t){x, y};
    if (previous) {
      lv_obj_t *line = lv_line_create(plot);
      lv_line_set_points(line, &c->points[i - 1], 2);
      lv_obj_set_style_line_color(line, lv_color_hex(UI_AMBER), 0);
      lv_obj_set_style_line_width(line, 2, 0);
    }
    previous = true;
  }
  int16_t x, y;
  const aprs_observation_t *o = &station->observation;
  if (o->has_position &&
      pota_map_project(map, o->latitude, o->longitude, &x, &y) && x >= 0 &&
      x < 596 && y >= 0 && y < 368) {
    ui_icon(plot,
            o->type == APRS_STATION_WEATHER  ? UI_ICON_WEATHER
            : o->type == APRS_STATION_FIXED  ? UI_ICON_HOME
            : o->type == APRS_STATION_MOBILE ? UI_ICON_APRS
                                             : UI_ICON_LOCATION,
            x - 14, y - 14, 28, UI_AMBER);
    lv_obj_t *t =
        ed_text(plot, o->identity, UI_TYPE_BODY, UI_TEXT,
                LV_CLAMP(0, x + 18, 420), LV_CLAMP(0, y - 22, 340), 174, 25);
    lv_obj_set_style_bg_color(t, lv_color_hex(UI_PAGE_SURFACE), 0);
    lv_obj_set_style_bg_opa(t, LV_OPA_80, 0);
  }
  ed_text(clip, "(c) OpenStreetMap contributors", UI_TYPE_SMALL, UI_MUTED, 4,
          332, 566, 22);
  lv_obj_t *minus = ed_button(clip, "−", 422, 4, 44, 44, map_zoom, c);
  lv_obj_set_user_data(minus, (void *)(intptr_t)-1);
  lv_obj_t *plus = ed_button(clip, "+", 526, 4, 44, 44, map_zoom, c);
  lv_obj_set_user_data(plus, (void *)(intptr_t)1);
  c->zoom_label = ed_text(clip, "1x", UI_TYPE_BODY, UI_TEXT, 472, 10, 48, 26);
  ed_center(c->zoom_label);
}
lv_obj_t *aprs_dossier_open(const aprs_station_t *station,
                            const pota_map_result_t *map,
                            pota_map_lease_t *lease, const aprs_track_t *track,
                            lv_event_cb_t close, lv_event_cb_t favorite,
                            lv_event_cb_t trail, lv_event_cb_t focus,
                            lv_obj_t **favorite_label) {
  const aprs_observation_t *o = &station->observation;
  lv_obj_t *scrim = ed_box(lv_layer_top(), 0, 0, 1024, 600);
  ed_page(scrim);
  lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *p = ed_box(scrim, 0, 0, 1024, 600);
  lv_obj_t *wifi = ed_header(p, "APRS Station", NULL, NULL);
  lv_obj_set_x(lv_obj_get_parent(wifi), 910);
  ed_icon_button(p, UI_ICON_CLOSE, 962, 3, close, NULL);
  lv_obj_t *fav = ed_button(p, "Favorite", 780, 64, 222, 46, favorite, NULL);
  *favorite_label = lv_obj_get_child(fav, 0);
  lv_obj_t *id =
      ed_text(p, o->identity, UI_TYPE_HERO, UI_TEXT, 24, 65, 574, 61);
  ed_identity(id);
  char text[800];
  snprintf(text, sizeof(text), "%s · %s", aprs_station_type_name(o->type),
           o->source_mask == APRS_SOURCE_BOTH         ? "APRS-IS + RF direct"
           : (o->source_mask & APRS_SOURCE_RF_DIRECT) ? "RF direct"
                                                      : "APRS-IS");
  ed_text(p, text, UI_TYPE_BODY, UI_MUTED, 24, 126, 574, 26);
  map_view(p, station, map, lease, track);
  ed_button(p, "Recent trail", 24, 516, 275, 43, trail, NULL);
  lv_obj_t *focus_button =
      ed_button(p, "Focus on map", 313, 516, 285, 43, focus, NULL);
  if (!o->has_position)
    lv_obj_add_state(focus_button, LV_STATE_DISABLED);
  editorial_rule(p, 300, 518, 1, 38);
  editorial_rule(p, 614, 104, 1, 450);
  char distance[40] = "--", bearing[40] = "--";
  if (o->has_position && isfinite(station->distance_miles))
    snprintf(distance, 40, "%.1f mi", station->distance_miles);
  if (o->has_position && isfinite(station->bearing_degrees))
    snprintf(bearing, 40, "%03.0f°", station->bearing_degrees);
  ed_metric(p, 638, 110, 173, 88, "DISTANCE", distance, "", "", UI_MINT, false);
  ed_metric(p, 829, 110, 173, 88, "BEARING", bearing, "", "", UI_MINT, false);
  editorial_rule(p, 817, 112, 1, 80);
  editorial_rule(p, 638, 202, 364, 1);
  ed_text(p, "POSITION", UI_TYPE_BODY, UI_MUTED, 638, 215, 364, 24);
  snprintf(text, sizeof(text), o->has_position ? "%.4f, %.4f" : "Not reported",
           o->latitude, o->longitude);
  lv_obj_t *position =
      ed_text(p, text, UI_TYPE_SECTION, UI_TEXT, 638, 247, 364, 33);
  ui_text_fit(position, UI_TYPE_SECTION);
  editorial_rule(p, 638, 287, 364, 1);
  const char *captions[] = {"SPEED", "COURSE", "ALTITUDE"};
  char values[3][40] = {"--", "--", "--"};
  if (o->has_speed && isfinite(o->speed_mph))
    snprintf(values[0], 40, "%.0f mph", o->speed_mph);
  if (o->has_course && isfinite(o->course_degrees))
    snprintf(values[1], 40, "%03.0f°", o->course_degrees);
  if (o->has_altitude && isfinite(o->altitude_feet))
    snprintf(values[2], 40, "%.0f ft", o->altitude_feet);
  for (unsigned i = 0; i < 3; i++) {
    ed_metric(p, 638 + i * 123, 299, 118, 66, captions[i], values[i], "", "",
              UI_MINT, false);
    if (i)
      editorial_rule(p, 632 + i * 123, 299, 1, 61);
  }
  editorial_rule(p, 638, 371, 364, 1);
  lv_obj_t *scroll = ed_box(p, 638, 378, 364, 178);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
  int y = 0;
  char heard[80] = "Time unknown";
  time_t at = o->heard_at_utc;
  struct tm tm;
  if (at > 0 && gmtime_r(&at, &tm))
    strftime(heard, 80, "%H:%M UTC", &tm);
  const char *names[] = {"LAST HEARD", "PACKETS", "PATH", "WEATHER"};
  char detail[4][160];
  snprintf(detail[0], 160, "%s", heard);
  snprintf(detail[1], 160, "%lu", (unsigned long)o->packet_count);
  snprintf(detail[2], 160, "%s", o->path[0] ? o->path : "Not reported");
  if (o->has_weather) {
    char t[24] = "--", h[24] = "--";
    if (isfinite(o->temperature_f))
      snprintf(t, 24, "%.0f°F", o->temperature_f);
    if (o->humidity_percent > 0 && o->humidity_percent <= 100)
      snprintf(h, 24, "%u%%", o->humidity_percent);
    snprintf(detail[3], 160, "%s / %s RH", t, h);
  } else
    strcpy(detail[3], "Not reported");
  for (unsigned i = 0; i < 4; i++) {
    ed_text(scroll, names[i], UI_TYPE_SMALL, UI_MUTED, 0, y, 111, 23);
    lv_obj_t *value =
        ed_text(scroll, detail[i], UI_TYPE_BODY, UI_AMBER, 116, y, 248, 0);
    lv_label_set_long_mode(value, LV_LABEL_LONG_WRAP);
    lv_obj_update_layout(value);
    int h = LV_MAX(30, lv_obj_get_height(value) + 8);
    editorial_rule(scroll, 0, y + h - 1, 364, 1);
    y += h;
  }
  char position_time[40] = "Not reported", heard_time[40] = "Not reported";
  time_t position_at = (time_t)o->position_at_utc;
  if (position_at > 0 && gmtime_r(&position_at, &tm))
    strftime(position_time, sizeof(position_time), "%Y-%m-%d %H:%M UTC", &tm);
  if (at > 0 && gmtime_r(&at, &tm))
    strftime(heard_time, sizeof(heard_time), "%Y-%m-%d %H:%M UTC", &tm);
  snprintf(text, sizeof(text),
           "Position observed %s\nLast heard %s\n%s\nRaw TNC2 packet\n%s",
           position_time, heard_time,
           o->comment[0] ? o->comment : "No status comment received", o->raw);
  lv_obj_t *raw =
      ed_text(scroll, text, UI_TYPE_SMALL, UI_MUTED, 0, y + 8, 364, 0);
  lv_label_set_long_mode(raw, LV_LABEL_LONG_WRAP);
  editorial_rule(p, 22, 568, 980, 1);
  ed_text(p,
          "Received observation · Source, position and weather ages may differ",
          UI_TYPE_SMALL, UI_MUTED, 24, 578, 978, 20);
  return scrim;
}
