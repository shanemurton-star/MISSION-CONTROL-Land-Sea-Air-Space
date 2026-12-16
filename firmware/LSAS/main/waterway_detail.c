#include "waterway_detail.h"
#include "editorial_widgets.h"
#include "maritime_profile.h"
#include "maritime_viewport.h"
#include "sharp_map.h"
#include "ui_icons.h"
#include "waterway_assets.h"
#include "waterway_geography.h"
#include "waterway_maps.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct {
  lv_obj_t *root, *panel, *map, *tabs[3], *body, *list, *summary[5],
      *zoom_label, *map_status;
  sharp_map_view_t *sharp;
  unsigned region, tab, count;
  const waterway_geography_t *geography;
  const waterway_map_t *cartography;
  maritime_vessel_t vessels[40];
  maritime_waterway_t gauge;
  int64_t now;
  double zoom, pan_x, pan_y;
  lv_point_t last, press;
  bool moved;
  int px[40], py[40];
  uint32_t ids[40];
} detail_t;
static const uint32_t motion_colors[] = {UI_MINT, UI_AMBER, 0xBBA2FF, UI_MUTED};
static void render(detail_t *d);
static void clamp_pan(detail_t *d);
static void request_detail(detail_t *d) {
  sharp_map_set(d->sharp, (584 - 584 * d->zoom) * .5 + d->pan_x,
                (360 - 360 * d->zoom) * .5 + d->pan_y, d->zoom, d->zoom);
}
static void destroyed(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  if (lv_event_get_target_obj(e) == d->root)
    lv_free(d);
}
static void close(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  lv_obj_delete(d->root);
}
static lv_obj_t *button(lv_obj_t *p, const char *s, int x, int y, int w,
                        lv_event_cb_t cb, void *data) {
  lv_obj_t *b = ed_button(p, s, x, y, w, 46, cb, data);
  return b;
}
static unsigned motion(const maritime_vessel_t *v) {
  if (v->navigation_status == 1)
    return 1;
  if (v->navigation_status == 5)
    return 2;
  if (isfinite(v->speed_knots) && v->speed_knots > .5 && v->speed_knots < 102.3)
    return 0;
  return 3;
}
static double merc(double lat) {
  return log(tan(3.141592653589793 / 4 + lat * 3.141592653589793 / 360));
}
static void project(detail_t *d, double lat, double lon, int *x, int *y) {
  const waterway_map_t *g = d->cartography;
  *x =
      (int)lround(((lon - g->west) / (g->east - g->west) - .5) * 584 * d->zoom +
                  292 + d->pan_x);
  *y = (int)lround(
      ((merc(g->north) - merc(lat)) / (merc(g->north) - merc(g->south)) - .5) *
          360 * d->zoom +
      180 + d->pan_y);
}
static void map_label(lv_layer_t *layer, const char *text, int x, int y, int w,
                      uint32_t color) {
  lv_draw_label_dsc_t t;
  lv_draw_label_dsc_init(&t);
  t.text = text;
  t.font = ui_type_font(UI_TYPE_CAPTION);
  t.color = lv_color_hex(color);
  lv_area_t a = {x, y, x + w - 1, y + 36};
  lv_draw_label(layer, &t, &a);
}
static void geographic_label(detail_t *d, lv_layer_t *layer, const lv_area_t *a,
                             const char *name, double lat, double lon, int dx,
                             int dy, int width) {
  int x, y;
  project(d, lat, lon, &x, &y);
  if (x < 0 || x > 584 || y < 0 || y > 360)
    return;
  map_label(layer, name, a->x1 + x + dx, a->y1 + y + dy, width, UI_TEXT);
}
static void draw_detailed(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  lv_area_t a;
  lv_obj_get_coords(d->map, &a);
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_draw_image_dsc_t image;
  lv_draw_image_dsc_init(&image);
  image.src = d->cartography->image;
  image.scale_x = image.scale_y = (int)(128 * d->zoom);
  image.pivot = (lv_point_t){0, 0};
  int x = a.x1 + (int)lround((584 - 584 * d->zoom) * .5 + d->pan_x),
      y = a.y1 + (int)lround((360 - 360 * d->zoom) * .5 + d->pan_y);
  const waterway_map_t *map = d->cartography;
  if (map->focus_image && d->zoom >= map->initial_zoom) {
    int fx, fy, rx, ry;
    project(d, map->focus_north, map->focus_west, &fx, &fy);
    project(d, map->focus_south, map->focus_east, &rx, &ry);
    if (fx <= 0 && fy <= 0 && rx >= 584 && ry >= 360) {
      image.src = map->focus_image;
      image.scale_x = (rx - fx) * 256 / 1168;
      image.scale_y = (ry - fy) * 256 / 720;
      x = a.x1 + fx;
      y = a.y1 + fy;
    }
  }
  lv_area_t image_area = {x, y, x + 1167, y + 719};
  if (!sharp_map_ready(d->sharp))
    lv_draw_image(layer, &image, &image_area);
  sharp_map_draw(d->sharp, layer, &a);
  lv_draw_triangle_dsc_t north;
  lv_draw_triangle_dsc_init(&north);
  north.color = lv_color_hex(UI_TEXT);
  north.opa = LV_OPA_COVER;
  north.p[0] = (lv_point_precise_t){a.x1 + 563, a.y1 + 36};
  north.p[1] = (lv_point_precise_t){a.x1 + 557, a.y1 + 49};
  north.p[2] = (lv_point_precise_t){a.x1 + 569, a.y1 + 49};
  lv_draw_triangle(layer, &north);
  for (unsigned k = 0; k < d->cartography->label_count; k++) {
    const waterway_map_label_t *p = &d->cartography->labels[k];
    if (d->zoom < p->min_zoom)
      continue;
    if (!p->leader) {
      geographic_label(d, layer, &a, p->text, p->lat, p->lon, p->dx, p->dy,
                       p->width);
      continue;
    }
    int lx, ly;
    project(d, p->lat, p->lon, &lx, &ly);
    if (lx < 0 || lx >= 584 || ly < 0 || ly >= 360)
      continue;
    int tx = lx + p->dx, ty = ly + p->dy;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(0x9DB9C4);
    line.width = 1;
    line.p1 = (lv_point_precise_t){a.x1 + lx, a.y1 + ly};
    line.p2 =
        (lv_point_precise_t){a.x1 + tx + (p->dx < 0 ? 72 : 0), a.y1 + ty + 10};
    lv_draw_line(layer, &line);
    map_label(layer, p->text, a.x1 + tx, a.y1 + ty, p->width, UI_TEXT);
  }
  for (unsigned i = 0; i < d->count; i++) {
    maritime_vessel_t *v = &d->vessels[i];
    int px, py;
    project(d, v->latitude, v->longitude, &px, &py);
    d->px[i] = px;
    d->py[i] = py;
    d->ids[i] = v->mmsi;
    if (px < 0 || px >= 584 || py < 0 || py >= 360)
      continue;
    double angle = 0;
    if (v->heading < 360)
      angle = v->heading;
    else if (isfinite(v->course) && v->course >= 0 && v->course < 360)
      angle = v->course;
    double r = angle * 3.141592653589793 / 180;
    const int hull[][2] = {{0, -10}, {5, -3}, {5, 7}, {-5, 7}, {-5, -3}};
    lv_point_precise_t q[5];
    for (unsigned j = 0; j < 5; j++) {
      q[j].x = a.x1 + px + hull[j][0] * cos(r) - hull[j][1] * sin(r);
      q[j].y = a.y1 + py + hull[j][0] * sin(r) + hull[j][1] * cos(r);
    }
    lv_draw_triangle_dsc_t tri;
    lv_draw_triangle_dsc_init(&tri);
    tri.color = lv_color_hex(d->now - v->position_received_at_utc > 300
                                 ? UI_MUTED
                                 : motion_colors[motion(v)]);
    tri.opa = LV_OPA_COVER;
    for (unsigned j = 1; j < 4; j++) {
      tri.p[0] = q[0];
      tri.p[1] = q[j];
      tri.p[2] = q[j + 1];
      lv_draw_triangle(layer, &tri);
    }
  }
}
static void contact(lv_event_t *e) {
  maritime_vessel_t *v = lv_event_get_user_data(e);
  detail_t *d = lv_obj_get_user_data(lv_event_get_target_obj(e));
  maritime_profile_open(v, d->now);
}
static void close_choice(lv_event_t *e) {
  lv_obj_delete(lv_event_get_user_data(e));
}
static void choose_contacts(detail_t *d, const size_t *indices, size_t count) {
  lv_obj_t *overlay = lv_obj_create(d->root);
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, 1024, 600);
  lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_70, 0);
  lv_obj_t *card = lv_obj_create(overlay);
  lv_obj_set_size(card, 850, 442);
  lv_obj_center(card);
  ui_theme_panel(card, 20);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  ui_text(card, "CHOOSE AIS CONTACT", UI_TYPE_SECTION, UI_TEXT, 0, 0, 600, 42);
  button(card, "CLOSE", 656, 0, 150, close_choice, overlay);
  lv_obj_t *list = lv_obj_create(card);
  lv_obj_set_pos(list, 0, 62);
  lv_obj_set_size(list, 806, 330);
  ui_theme_panel(list, 6);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  for (size_t i = 0; i < count; i++) {
    maritime_vessel_t *v = &d->vessels[indices[i]];
    char label[100];
    snprintf(label, sizeof(label), "%.39s / MMSI %lu",
             v->name[0] ? v->name : "UNNAMED", (unsigned long)v->mmsi);
    lv_obj_t *row = button(list, label, 0, i * 54, 784, contact, v);
    lv_obj_set_user_data(row, d);
  }
}
static void pointer(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  lv_indev_t *input = lv_indev_active();
  if (!input)
    return;
  lv_point_t p;
  lv_indev_get_point(input, &p);
  switch (lv_event_get_code(e)) {
  case LV_EVENT_PRESSED:
    d->last = d->press = p;
    d->moved = false;
    break;
  case LV_EVENT_PRESSING:
    if (abs(p.x - d->press.x) + abs(p.y - d->press.y) > 8)
      d->moved = true;
    if (d->moved) {
      d->pan_x += p.x - d->last.x;
      d->pan_y += p.y - d->last.y;
      clamp_pan(d);
      request_detail(d);
      lv_obj_invalidate(d->map);
    }
    d->last = p;
    break;
  case LV_EVENT_SHORT_CLICKED:
    if (!d->moved) {
      lv_area_t a;
      lv_obj_get_coords(d->map, &a);
      size_t candidates[40];
      size_t n = maritime_viewport_hits(d->px, d->py, d->ids, d->count,
                                        p.x - a.x1, p.y - a.y1, candidates, 40);
      if (n == 1)
        maritime_profile_open(&d->vessels[candidates[0]], d->now);
      else if (n > 1)
        choose_contacts(d, candidates, n);
    }
    break;
  default:
    break;
  }
}
static void clamp_pan(detail_t *d) {
  double x = 584 * (d->zoom - 1) / 2, y = 360 * (d->zoom - 1) / 2;
  d->pan_x = fmax(-x, fmin(x, d->pan_x));
  d->pan_y = fmax(-y, fmin(y, d->pan_y));
}
static void reset_view(detail_t *d) {
  d->zoom = d->cartography->initial_zoom;
  d->pan_x = d->pan_y = 0;
  if (d->zoom > 1) {
    int x, y;
    project(d, d->cartography->focus_lat, d->cartography->focus_lon, &x, &y);
    d->pan_x = 292 - x;
    d->pan_y = 180 - y;
  }
  clamp_pan(d);
}
static void zoom_text(detail_t *d) {
  if (d->zoom_label) {
    char text[80];
    snprintf(text, sizeof(text), "%dx", (int)d->zoom);
    lv_label_set_text(d->zoom_label, text);
  }
}
static void zoom(lv_event_t *e) {
  detail_t *d = lv_obj_get_user_data(lv_event_get_target_obj(e));
  int step = (int)(intptr_t)lv_event_get_user_data(e);
  if (!step)
    reset_view(d);
  else {
    double before = d->zoom;
    d->zoom = fmax(1, fmin(4, d->zoom * (step > 0 ? 2 : .5)));
    d->pan_x *= d->zoom / before;
    d->pan_y *= d->zoom / before;
    clamp_pan(d);
  }
  zoom_text(d);
  request_detail(d);
  lv_obj_invalidate(d->map);
}
static void tab(lv_event_t *e) {
  detail_t *d = lv_obj_get_user_data(lv_event_get_target_obj(e));
  d->tab = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  render(d);
}
static void open_conditions(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  d->tab = 1;
  render(d);
}
static void waterway_traffic(detail_t *d) {
  lv_obj_t *left = lv_obj_create(d->body);
  lv_obj_set_pos(left, 0, 0);
  lv_obj_set_size(left, 584, 398);
  ui_theme_panel(left, 0);
  lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
  lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);
  d->map = lv_obj_create(left);
  lv_obj_remove_style_all(d->map);
  lv_obj_set_pos(d->map, 0, 38);
  lv_obj_set_size(d->map, 584, 360);
  lv_obj_set_style_bg_color(d->map, lv_color_hex(0x183D3E), 0);
  lv_obj_set_style_bg_opa(d->map, LV_OPA_COVER, 0);
  lv_obj_add_flag(d->map, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(d->map, LV_OBJ_FLAG_SCROLLABLE);
  d->sharp = sharp_map_attach(d->map, d->cartography->full_extent_map, 584, 360,
                              LV_EVENT_ALL);
  request_detail(d);
  lv_obj_add_event_cb(d->map, draw_detailed, LV_EVENT_DRAW_MAIN, d);
  lv_obj_add_event_cb(d->map, pointer, LV_EVENT_ALL, d);
  ui_text(left, d->cartography->map_title, UI_TYPE_SECTION, UI_TEXT, 16, 7, 320,
          32);
  d->zoom_label = ui_text(left, "", UI_TYPE_SMALL, UI_MUTED, 407, 10, 40, 26);
  zoom_text(d);
  sharp_map_status_label(d->sharp, d->map_status);
  sharp_map_status_prefix(d->sharp, "Notices offline / ");
  lv_obj_t *north = ui_text(d->map, "N", UI_TYPE_BODY, UI_TEXT, 548, 8, 30, 28);
  lv_obj_set_style_text_align(north, LV_TEXT_ALIGN_CENTER, 0);
  const char *z[] = {"+", "−", "Reset"};
  for (unsigned i = 0; i < 3; i++) {
    lv_obj_t *b = button(left, z[i],
                         i == 0   ? 450
                         : i == 1 ? 356
                                  : 500,
                         0, i == 2 ? 84 : 44, zoom,
                         (void *)(intptr_t)(i == 0   ? 1
                                            : i == 1 ? -1
                                                     : 0));
    lv_obj_set_user_data(b, d);
  }
  const char *legend[] = {"Moving", "Anchored", "Moored", "Unknown"};
  for (unsigned i = 0; i < 4; i++) {
    lv_obj_t *dot = lv_obj_create(d->map);
    lv_obj_remove_style_all(dot);
    lv_obj_set_pos(dot, 100 + i * 116, 336);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_style_bg_color(dot, lv_color_hex(motion_colors[i]), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    ui_text(d->map, legend[i], UI_TYPE_SMALL, UI_TEXT, 111 + i * 116, 330, 104,
            24);
  }
  lv_obj_t *right = lv_obj_create(d->body);
  lv_obj_set_pos(right, 596, 0);
  lv_obj_set_size(right, 404, 398);
  ui_theme_panel(right, 8);
  lv_obj_clear_flag(right, LV_OBJ_FLAG_SCROLLABLE);
  ui_text(right, "Nearby vessels", UI_TYPE_SECTION, UI_TEXT, 8, 2, 360, 32);
  ui_text(right, "Tap for profile & status", UI_TYPE_CAPTION, UI_ICON, 8, 34,
          360, 26);
  d->list = lv_obj_create(right);
  lv_obj_remove_style_all(d->list);
  lv_obj_set_pos(d->list, 0, 67);
  lv_obj_set_size(d->list, 386, 242);
  lv_obj_set_scroll_dir(d->list, LV_DIR_VER);
  for (unsigned i = 0; i < d->count; i++) {
    maritime_vessel_t *v = &d->vessels[i];
    unsigned state = motion(v);
    lv_obj_t *row = lv_button_create(d->list);
    lv_obj_set_pos(row, 0, i * 76);
    lv_obj_set_size(row, 382, 72);
    ui_theme_control(row, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    editorial_rule(row, 0, 71, 380, 1);
    lv_obj_set_user_data(row, d);
    lv_obj_add_event_cb(row, contact, LV_EVENT_SHORT_CLICKED, v);
    lv_obj_t *dot = lv_obj_create(row);
    lv_obj_remove_style_all(dot);
    lv_obj_set_pos(dot, 10, 22);
    lv_obj_set_size(dot, 10, 10);
    lv_obj_set_style_bg_color(dot, lv_color_hex(motion_colors[state]), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    ui_text(row, v->name[0] ? v->name : "UNNAMED VESSEL", UI_TYPE_BODY, UI_TEXT,
            30, 4, 250, 26);
    char speed[28] = "SOG --";
    if (isfinite(v->speed_knots) && v->speed_knots >= 0 &&
        v->speed_knots < 102.3)
      snprintf(speed, sizeof(speed), "%.1f KN", v->speed_knots);
    const char *states[] = {"MOVING", "ANCHORED", "MOORED", "UNKNOWN"};
    char s[100];
    snprintf(s, sizeof(s), "%s / %s", speed, states[state]);
    ui_text(row, s, UI_TYPE_CAPTION, motion_colors[state], 30, 30, 250, 24);
    long long age = d->now > v->position_received_at_utc
                        ? d->now - v->position_received_at_utc
                        : 0;
    if (age < 60)
      snprintf(s, sizeof(s), "%lld s ago", age);
    else
      snprintf(s, sizeof(s), "%lld min ago", age / 60);
    ui_text(row, s, UI_TYPE_SMALL, UI_MUTED, 280, 30, 92, 24);
  }
  if (!d->count)
    ui_text(d->list, "No recent AIS contacts in the regional sample.",
            UI_TYPE_BODY, UI_MUTED, 12, 26, 350, 90);
  ui_text(right, "Nearby AIS contacts do not identify a lock queue.",
          UI_TYPE_SMALL, UI_MUTED, 8, 312, 370, 34);
  button(right, "Open Conditions", 8, 344, 370, open_conditions, d);
}
static void render(detail_t *d) {
  for (unsigned i = 0; i < 3; i++) {
    if (d->tab == i)
      lv_obj_add_state(d->tabs[i], LV_STATE_CHECKED);
    else
      lv_obj_remove_state(d->tabs[i], LV_STATE_CHECKED);
  }
  lv_obj_clean(d->body);
  d->sharp = NULL;
  d->map = NULL;
  d->zoom_label = NULL;
  if (d->map_status)
    lv_label_set_text(d->map_status, "Official notices: not connected");
  d->list = NULL;
  char s[280];
  unsigned counts[5] = {d->count, 0, 0, 0, 0};
  for (unsigned i = 0; i < d->count; i++)
    counts[1 + motion(&d->vessels[i])]++;
  for (unsigned i = 0; i < 5; i++) {
    snprintf(s, sizeof(s), "%u", counts[i]);
    lv_label_set_text(d->summary[i], s);
  }
  if (d->tab == 0) {
    waterway_traffic(d);
    return;
  }
  if (d->tab == 1) {
    bool valid = d->gauge.valid && isfinite(d->gauge.level_m_igld85) &&
                 d->gauge.level_observed_at_utc > 0 &&
                 d->gauge.level_observed_at_utc <= d->now + 30 &&
                 d->now - d->gauge.level_observed_at_utc <= 1200;
    const char *ids[] = {"9076070", "9063012", "9044030", "9014080", "8311030"};
    ui_text(d->body,
            d->region == 1 ? "NIAGARA RIVER REFERENCE / NOT CANAL LEVEL"
                           : "NEARBY NOAA STATION",
            UI_TYPE_SECTION, UI_TEXT, 12, 20, 900, 40);
    if (valid)
      snprintf(s, sizeof(s),
               "%s / station %s\n%.3f m IGLD85 / preliminary / observed %lld "
               "min ago\n%s UTC",
               d->gauge.station_name, ids[d->region], d->gauge.level_m_igld85,
               (long long)((d->now - d->gauge.level_observed_at_utc) / 60),
               d->gauge.observed_utc);
    else
      snprintf(s, sizeof(s), "%s\n%s",
               ids[d->region][0]
                   ? "NOAA level unavailable or stale"
                   : "No configured local gauge for this waterway",
               ids[d->region]);
    ui_text(d->body, s, UI_TYPE_BODY, valid ? UI_ICON : UI_MUTED, 12, 84, 900,
            140);
    ui_text(d->body,
            "Station observation, not local clearance or a lake-wide "
            "average.\nWind, waves and verified operating conditions are not "
            "connected.\nNOAA freshness is independent of AIS connectivity.",
            UI_TYPE_BODY, UI_MUTED, 12, 230, 900, 140);
  } else {
    ui_text(d->body, "OFFICIAL NOTICES / NOT CONNECTED", UI_TYPE_SECTION,
            UI_AMBER, 12, 20, 900, 42);
    ui_text(
        d->body,
        "No verified official notice or transit feed is connected for this "
        "waterway.\nAIS contacts are not lock assignments or a queue.\nWait "
        "times, lock operating status and transit ETAs are "
        "unavailable.\n\nPublic Seaway / USACE pages need a verified machine "
        "interface,\ncoverage, timestamps and reuse terms before integration.",
        UI_TYPE_BODY, UI_MUTED, 12, 90, 910, 260);
  }
}
static void fill_snapshot(detail_t *d, const maritime_snapshot_t *snapshot,
                          int64_t now) {
  const waterway_geography_t *g = d->geography;
  d->count = 0;
  d->now = now;
  for (unsigned i = 0; i < snapshot->vessel_count && i < 40; i++) {
    const maritime_vessel_t *v = &snapshot->vessels[i];
    if (!v->mmsi || !isfinite(v->latitude) || !isfinite(v->longitude) ||
        v->latitude < g->south || v->latitude > g->north ||
        v->longitude < g->west || v->longitude > g->east ||
        v->position_received_at_utc <= 0 || now <= 1704067200 ||
        v->position_received_at_utc > now + 30 ||
        now - v->position_received_at_utc > 1800)
      continue;
    d->vessels[d->count++] = *v;
  }
  int gauge = d->region == 0   ? 0
              : d->region == 1 ? 1
              : d->region == 4 ? 2
              : d->region == 2 ? 3
              : d->region == 3 ? 4
                               : -1;
  if (gauge >= 0)
    d->gauge = snapshot->waterways[gauge];
}
static void refresh(lv_event_t *e) {
  detail_t *d = lv_event_get_user_data(e);
  maritime_result_t *latest = lv_malloc(sizeof(*latest));
  if (!latest)
    return;
  if (maritime_service_copy_latest(latest)) {
    int scroll = d->list ? lv_obj_get_scroll_y(d->list) : 0;
    fill_snapshot(d, &latest->snapshot, time(NULL));
    render(d);
    if (d->list) {
      lv_obj_update_layout(d->root);
      lv_obj_scroll_to_y(d->list, scroll, LV_ANIM_OFF);
    }
  }
  lv_free(latest);
}
void waterway_detail_open(unsigned region, const maritime_snapshot_t *snapshot,
                          int64_t now) {
  if (region >= 5 || !snapshot)
    return;
  detail_t *d = lv_malloc_zeroed(sizeof(*d));
  if (!d)
    return;
  d->region = region;
  d->cartography = &waterway_maps[region];
  d->now = now;
  reset_view(d);
  const waterway_geography_t *g = waterway_asset_get(region);
  d->geography = g;
  fill_snapshot(d, snapshot, now);
  d->root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(d->root);
  lv_obj_set_size(d->root, 1024, 600);
  lv_obj_set_style_bg_color(d->root, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_set_style_bg_opa(d->root, LV_OPA_COVER, 0);
  lv_obj_add_flag(d->root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(d->root, destroyed, LV_EVENT_DELETE, d);
  {
    lv_obj_t *wifi = ed_header(d->root, d->cartography->title, NULL, NULL);
    lv_obj_set_x(lv_obj_get_parent(wifi), 910);
    lv_obj_set_width(lv_obj_get_child(d->root, 2), 360);
    ed_icon_button(d->root, UI_ICON_CLOSE, 962, 5, close, d);
    lv_obj_t *refresh_button = button(d->root, "Refresh", 807, 55, 132, refresh, d);
    lv_obj_set_height(refresh_button, 28);
    lv_obj_center(lv_obj_get_child(refresh_button, 0));
    lv_obj_set_ext_click_area(refresh_button, 8);
    const char *tabs[] = {"Traffic", "Conditions", "Notices"};
    for (unsigned i = 0; i < 3; i++) {
      d->tabs[i] = button(d->root, tabs[i], 480 + i * 140, 5, 132, tab,
                          (void *)(uintptr_t)i);
      lv_obj_set_user_data(d->tabs[i], d);
    }
    ed_text(d->root, "Received AIS sample · Partial coverage", UI_TYPE_BODY,
            UI_MUTED, 22, 57, 520, 26);
    const char *captions[] = {"NEARBY", "MOVING", "ANCHORED", "MOORED",
                              "UNKNOWN"};
    for (unsigned i = 0; i < 5; i++) {
      ui_metric_t m =
          ed_metric(d->root, 22 + i * 198, 85, 188, 70, captions[i], "0", "",
                    "", i ? motion_colors[i - 1] : UI_MINT, false);
      d->summary[i] = m.value;
      if (i)
        editorial_rule(d->root, 12 + i * 198, 86, 1, 69);
    }
    d->body = lv_obj_create(d->root);
    lv_obj_remove_style_all(d->body);
    lv_obj_set_pos(d->body, 12, 164);
    lv_obj_set_size(d->body, 1000, 398);
    lv_obj_clear_flag(d->body, LV_OBJ_FLAG_SCROLLABLE);
    d->map_status = ui_text(d->root, "Official notices: not connected",
                            UI_TYPE_SMALL, UI_AMBER, 20, 566, 366, 26);
    editorial_rule(d->root, 604, 164, 1, 398);
    editorial_rule(d->root, 22, 562, 980, 1);
    render(d);
    ui_text(d->root,
            "© OpenStreetMap contributors / openstreetmap.org/copyright · "
            "Natural Earth",
            UI_TYPE_SMALL, UI_MUTED, 390, 566, 620, 26);
    return;
  }
}
