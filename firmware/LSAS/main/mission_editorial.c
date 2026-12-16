#include "mission_editorial.h"
#include "editorial_widgets.h"
#include "ham_overview.h"
#include "mission_editorial_art.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "ui_theme.h"
#include "weather_locked_art.h"
#include "weather_icons.h"
#include "weather_locked_fonts.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Native-space baselines, from the approved 1620x971 reference. No card roles.
 */
static struct {
  lv_obj_t *root, *date, *clock[2], *values[5][4], *status[5];
  lv_obj_t *weather_art, *degree, *unit, *direction;
  bool current[5];
} view;
static void set(lv_obj_t *o, const char *s) {
  if (o && strcmp(lv_label_get_text(o), s))
    lv_label_set_text(o, s);
}
static void color(lv_obj_t *o, uint32_t c) {
  if (!lv_color_eq(lv_obj_get_style_text_color(o, 0), lv_color_hex(c)))
    lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
}
static void font(lv_obj_t *o, const lv_font_t *f, int baseline, int lines) {
  if (lv_obj_get_style_text_font(o, 0) != f)
    lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_y(o, baseline - f->line_height + f->base_line);
  lv_obj_set_height(o, f->line_height * lines);
}
static lv_obj_t *text(const char *s, const lv_font_t *f, uint32_t c, int x,
                      int baseline, int w, int lines) {
  lv_obj_t *o = lv_label_create(view.root);
  lv_obj_remove_style_all(o);
  lv_label_set_text(o, s);
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
  lv_obj_set_pos(o, x, baseline - f->line_height + f->base_line);
  lv_obj_set_size(o, w, f->line_height * lines);
  lv_label_set_long_mode(o, lines > 1 ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static lv_obj_t *box(int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(view.root);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                           LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static void rule(int x,int y,int w,int h){editorial_rule(view.root,x,y,w,h);}
static lv_obj_t *image(const lv_image_dsc_t *a, int x, int y, int w) {
  lv_obj_t *o = lv_image_create(view.root);
  lv_image_set_src(o, a);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, lround(w * (double)a->header.h / a->header.w));
  lv_image_set_inner_align(o, LV_IMAGE_ALIGN_CONTAIN);
  lv_image_set_antialias(o, true);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static void hit(int x,int y,int w,int h,lv_event_cb_t action){editorial_hit(view.root,x,y,w,h,action);}
void mission_editorial_reset(void) { memset(&view, 0, sizeof(view)); }
bool mission_editorial_active(void) { return view.root != NULL; }
void mission_editorial_create(const lv_event_cb_t actions[5], const char *call,
                              const char *grid, lv_event_cb_t menu) {
  mission_editorial_reset();
  view.root = lv_screen_active();
  ui_theme_page(view.root);
  lv_obj_set_style_pad_all(view.root, 0, 0);
  lv_obj_clear_flag(view.root, LV_OBJ_FLAG_SCROLLABLE);
  const int areas[5][4] = {{23, 65, 349, 451},
                           {373, 65, 310, 207},
                           {684, 65, 319, 207},
                           {373, 273, 310, 243},
                           {684, 273, 319, 243}};
  for (unsigned i = 0; i < 5; i++)
    hit(areas[i][0], areas[i][1], areas[i][2], areas[i][3], actions[i]);
  hit(23, 5, 44, 44, menu);
  image(&wx_art_menu, 33, 17, 26);
  image(&wx_art_wifi, 971, 15, 31);
  lv_obj_t *o = text("MISSION CONTROL", &mc_title, UI_TEXT, 83, 39, 560, 1);
  lv_obj_set_style_text_letter_space(o, 1, 0);
  view.date =
      text("Waiting for time", &mission_value_font, UI_TEXT, 747, 34, 202, 1);
  rule(23, 54, 980, 1);
  rule(372, 72, 1, 434);
  rule(683, 74, 1, 193);
  rule(386, 272, 617, 1);
  rule(683, 287, 1, 212);
  rule(23, 516, 980, 1);
  o = text("Weather", &mc_title, UI_TEXT, 38, 102, 171, 1);
  lv_obj_set_style_text_letter_space(o, 2, 0);
  view.status[0] = text("NWS", &wx_small, UI_MUTED, 212, 99, 148, 1);
  const char *headings[] = {"Maritime", "Aircraft", "Satellites",
                            "RF Operations"};
  const int hx[] = {403, 711, 402, 713}, hb[] = {97, 97, 310, 310};
  for (unsigned i = 0; i < 4; i++) {
    o = text(headings[i], &mc_heading, UI_TEXT, hx[i], hb[i],
             i == 3 ? 290 : 273, 1);
    if (i == 1 || i == 3)
      lv_obj_set_style_text_letter_space(o, 1, 0);
  }
  /* A clipping viewport prevents any condition artwork reaching the
   * temperature. CONTAIN scales the entire source, including precipitation,
   * into this area. */
  lv_obj_t *weather_viewport = box(93, 132, 202, 132);
  view.weather_art = lv_image_create(weather_viewport);
  lv_obj_remove_style_all(view.weather_art);
  lv_obj_set_size(view.weather_art, 202, 132);
  lv_image_set_src(view.weather_art, &wx_art_unreported);
  lv_image_set_inner_align(view.weather_art, LV_IMAGE_ALIGN_CONTAIN);
  lv_image_set_antialias(view.weather_art, true);
  lv_obj_clear_flag(view.weather_art,
                    LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  view.values[0][0] = text("--", &mc_temperature, UI_TEXT, 93, 363, 259, 1);
  view.degree = box(233, 279, 23, 23);
  lv_obj_set_style_border_width(view.degree, 5, 0);
  lv_obj_set_style_border_color(view.degree, lv_color_hex(UI_TEXT), 0);
  lv_obj_set_style_radius(view.degree, LV_RADIUS_CIRCLE, 0);
  view.unit = text("F", &mc_unit, UI_TEXT, 266, 318, 44, 1);
  view.values[0][1] =
      text("Unavailable", &mc_condition, UI_TEXT, 97, 408, 257, 1);
  o = text("Wind", &mission_label_font, UI_MUTED, 54, 455, 92, 1);
  lv_obj_set_style_text_letter_space(o, 1, 0);
  o = text("Alerts", &mission_label_font, UI_MUTED, 54, 490, 92, 1);
  lv_obj_set_style_text_letter_space(o, 1, 0);
  view.values[0][2] = text("--", &mc_summary, UI_TEXT, 154, 455, 195, 1);
  view.direction = text("", &mc_body, UI_MUTED, 244, 454, 108, 1);
  lv_obj_set_style_text_letter_space(view.direction, 1, 0);
  view.values[0][3] = text("Unavailable", &mc_body, UI_MUTED, 154, 490, 200, 1);
  image(&mc_art_ship, MC_ART_SHIP_X, MC_ART_SHIP_Y, mc_art_ship.header.w);
  image(&mc_art_aircraft, MC_ART_AIRCRAFT_X, MC_ART_AIRCRAFT_Y,
        mc_art_aircraft.header.w);
  image(&mc_art_satellite, MC_ART_SATELLITE_X, MC_ART_SATELLITE_Y,
        mc_art_satellite.header.w);
  image(&mc_art_radio, MC_ART_RADIO_X, MC_ART_RADIO_Y, mc_art_radio.header.w);
  view.values[1][0] =
      text("--", &mc_satellite_count, UI_TEXT, 559, 150, 114, 1);
  lv_obj_set_style_text_letter_space(view.values[1][0], 4, 0);
  view.values[2][0] =
      text("--", &mc_satellite_count, UI_TEXT, 880, 149, 120, 1);
  lv_obj_set_style_text_letter_space(view.values[2][0], 4, 0);
  view.values[3][0] =
      text("--", &mc_satellite_count, UI_TEXT, 537, 369, 140, 1);
  view.values[4][0] = text("--", &mc_outlook, UI_MUTED, 833, 365, 170, 1);
  lv_obj_set_style_text_letter_space(view.values[4][0], 4, 0);
  const char *caps[] = {"VESSELS", "IN RANGE", "ABOVE HORIZON", "HF OUTLOOK"};
  const int cx[] = {559, 881, 534, 836}, cb[] = {169, 169, 389, 388},
            cw[] = {116, 122, 143, 167};
  for (unsigned i = 0; i < 4; i++) {
    o = text(caps[i], i == 2 ? &mission_status_font : &wx_small, UI_MUTED,
             cx[i], cb[i], cw[i], 1);
    lv_obj_set_style_text_letter_space(o, 2, 0);
  }
  const char *rows[4][3] = {{"Moving", "Passages/24h", ""},
                            {"Listed", "Nearest", "Distance"},
                            {"Tracking", "In pass", "Next UTC"},
                            {"Solar flux", "Kp-index", "A-index"}};
  for (unsigned i = 1; i < 5; i++) {
    bool bottom = i >= 3;
    int x = i == 1 || i == 3 ? 403 : 717;
    int vx = i == 1 ? 548 : i == 2 ? 837 : i == 3 ? 535 : 849;
    for (unsigned r = 1; r < 4; r++) {
      int b = bottom ? 429 + (r - 1) * 26 : 203 + (r - 1) * 25;
      if (!(i == 1 && r == 3))
        text(rows[i - 1][r - 1], &mc_body, UI_MUTED, x, b - (bottom ? 1 : 0),
             vx - x - 5, 1);
      view.values[i][r] = text(
          "--", &mc_body, i == 1 && r == 3 ? UI_MUTED : UI_AMBER,
          i == 1 && r == 3 ? 403 : vx, b,
          i == 1 && r == 3 ? 271 : (i == 1 || i == 3 ? 675 - vx : 1003 - vx),
          1);
    }
    view.status[i] = text("", &mission_status_font, UI_MUTED, x,
                          bottom ? 509 : 266, i == 1 || i == 3 ? 273 : 286, 1);
  }
  o = text("LOCAL", &mc_body, UI_MUTED, 23, 551, 78, 1);
  lv_obj_set_style_text_letter_space(o, 2, 0);
  view.clock[0] =
      text("--:--:--", &mission_clock_font, UI_TEXT, 103, 551, 150, 1);
  o = text("UTC", &mc_body, UI_MUTED, 846, 551, 50, 1);
  lv_obj_set_style_text_letter_space(o, 2, 0);
  view.clock[1] =
      text("--:--:--", &mission_clock_font, UI_TEXT, 899, 551, 104, 1);
  lv_obj_set_style_text_align(view.clock[1], LV_TEXT_ALIGN_RIGHT, 0);
  char station[96];
  snprintf(station, sizeof(station), "%s • %s",
           call && call[0] ? call : "SET CALLSIGN",
           grid && grid[0] ? grid : "SET GRID");
  o = text(station, &mission_footer_font, UI_TEXT, 271, 550, 484, 1);
  lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_letter_space(o, 2, 0);
  lv_point_t size;
  lv_text_get_size(&size, station, &mission_footer_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  if (size.x > 484)
    font(o, &mission_value_font, 550, 1);
}
void mission_editorial_clock(const char *local, const char *date,
                             const char *utc) {
  if (!view.root)
    return;
  set(view.clock[0], local);
  set(view.clock[1], utc);
  set(view.date, date);
  font(view.date, &wx_date, 34, 1);
}
void mission_editorial_status(unsigned tile, const char *status) {
  if (tile >= 5 || !view.root)
    return;
  view.current[tile] = !strcmp(status, "LIVE") || !strcmp(status, "CURRENT");
  if (tile == 0)
    return;
  set(view.status[tile], "");
  color(view.status[tile], view.current[tile] ? UI_MUTED : UI_AMBER);
}
void mission_editorial_row(unsigned tile, unsigned row, const char *value,
                           uint32_t semantic) {
  if (tile >= 5 || row >= 4 || !view.values[tile][row])
    return;
  lv_obj_t *o = view.values[tile][row];
  set(o, value);
  uint32_t c = row ? UI_AMBER : UI_TEXT;
  if (tile == 1 && row == 3)
    c = UI_MUTED;
  if (!row && tile > 0 && tile < 4) {
    const lv_font_t *f = &mc_satellite_count;
    int spacing = tile == 3 ? 0 : 4;
    lv_point_t size;
    lv_text_get_size(&size, value, f, spacing, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    if (size.x > lv_obj_get_style_width(o, 0)) {
      f = &ui_metric_font;
      spacing = 0;
    }
    font(o, f, tile == 1 ? 150 : tile == 2 ? 149 : 369, 1);
    lv_obj_set_style_text_letter_space(o, spacing, 0);
  }
  if (tile == 4 && !row) {
    c = view.current[tile]
            ? (semantic == 0x39D98A || semantic == 0x14EF70 ? UI_MINT
               : !strcmp(value, "POOR") ? UI_EDITORIAL_DANGER
                                        : UI_AMBER)
            : UI_MUTED;
    lv_point_t size;
    lv_text_get_size(&size, value, &mc_outlook, 4, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    bool small = size.x > 170;
    font(o, small ? &mission_header_font : &mc_outlook, 365, 1);
    lv_obj_set_style_text_letter_space(o, small ? 0 : 4, 0);
  }
  if (row) {
    const lv_font_t *f = &mc_body;
    lv_point_t size;
    lv_text_get_size(&size, value, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int baseline = tile >= 3 ? 429 + (row - 1) * 26 : 203 + (row - 1) * 25;
    int width = lv_obj_get_style_width(o, 0);
    if (size.x > width) {
      f = &mission_value_font;
      lv_text_get_size(&size, value, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      if (size.x > width) {
        f = &mission_status_font;
        lv_text_get_size(&size, value, f, 0, 0, LV_COORD_MAX,
                         LV_TEXT_FLAG_NONE);
      }
    }
    font(o, f, baseline, 1);
    lv_label_set_long_mode(o, size.x > width ? LV_LABEL_LONG_SCROLL_CIRCULAR
                                             : LV_LABEL_LONG_DOT);
  }
  color(o, c);
}
void mission_editorial_clear(unsigned tile, const char *status) {
  if (tile >= 5 || !view.root)
    return;
  mission_editorial_status(tile, status);
  for (unsigned r = 0; r < 4; r++)
    mission_editorial_row(tile, r, "--", UI_MUTED);
}
void mission_editorial_weather(const weather_snapshot_t *w, bool fahrenheit,
                               weather_status_t status) {
  if (!view.root)
    return;
  bool usable = w && w->schema_version;
  char value[96];
  /* Overview shows measurements only; freshness remains available in detail
   * pages. */
  set(view.status[0], "NWS");
  lv_obj_set_style_text_letter_space(view.status[0], 3, 0);
  color(view.status[0], UI_MUTED);
  if (usable && isfinite(w->temperature_f) && fabs(w->temperature_f) < 1000)
    snprintf(value, sizeof(value), "%.0f",
             fahrenheit ? w->temperature_f : (w->temperature_f - 32) / 1.8);
  else
    snprintf(value, sizeof(value), "--");
  lv_point_t extent;
  lv_text_get_size(&extent, value, &mc_temperature, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  const lv_font_t *f =
      extent.x > 200 ? &mc_temperature_compact : &mc_temperature;
  font(view.values[0][0], f, 363, 1);
  set(view.values[0][0], value);
  lv_text_get_size(&extent, value, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_obj_set_x(view.degree, 94 + extent.x + 2);
  lv_obj_set_x(view.unit, 94 + extent.x + 33);
  set(view.unit, fahrenheit ? "F" : "C");
  const char *condition =
      usable && w->condition[0] ? w->condition : "Condition not reported";
  set(view.values[0][1], condition);
  lv_obj_set_style_text_letter_space(view.values[0][1], 3, 0);
  lv_text_get_size(&extent, condition, &mc_condition, 3, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  if (extent.x > 257) {
    lv_obj_set_style_text_letter_space(view.values[0][1], 1, 0);
    lv_text_get_size(&extent, condition, &mc_body, 1, 0, 257,
                     LV_TEXT_FLAG_NONE);
    const lv_font_t *f = &mc_body;
    int baseline = 394, lines = 2;
    if (extent.y > 2 * mc_body.line_height) {
      f = &mc_body;
      baseline = 390;
      lv_text_get_size(&extent, condition, f, 1, 0, 257, LV_TEXT_FLAG_NONE);
      if (extent.y > 2 * f->line_height) {
        f = &wx_small;
        baseline = 383;
        lines = 3;
      }
    }
    font(view.values[0][1], f, baseline, lines);
    lv_label_set_long_mode(view.values[0][1], LV_LABEL_LONG_WRAP);
  } else {
    font(view.values[0][1], &mc_condition, 408, 1);
    lv_label_set_long_mode(view.values[0][1], LV_LABEL_LONG_DOT);
  }
  const lv_image_dsc_t *art = weather_condition_asset(usable ? w->condition : NULL, usable ? w->condition_icon : NULL);
  if (lv_image_get_src(view.weather_art) != art)
    lv_image_set_src(view.weather_art, art);
  /* The cloud reference has a transparent lower margin. Preserve its approved
   * silhouette size; all other full-height assets fit the fixed 132px viewport.
   */
  lv_obj_set_size(view.weather_art, 202, art == &wx_art_cloud ? 162 : 132);
  lv_obj_set_pos(view.weather_art, 0, 0);
  if (usable && isfinite(w->wind_speed_mph) && w->wind_speed_mph >= 0 &&
      w->wind_speed_mph < 1000)
    snprintf(value, sizeof(value), "%.0f %s",
             w->wind_speed_mph * (fahrenheit ? 1 : 1.609344),
             fahrenheit ? "mph" : "km/h");
  else
    snprintf(value, sizeof(value), "--");
  set(view.values[0][2], value);
  lv_text_get_size(&extent, value, &mc_summary, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  lv_obj_set_width(view.values[0][2], extent.x + 1);
  lv_obj_set_x(view.direction, 154 + extent.x + 12);
  lv_obj_set_width(view.direction, LV_MAX(1, 355 - (154 + extent.x + 12)));
  set(view.direction,
      usable && isfinite(w->wind_speed_mph) ? w->wind_direction : "");
  bool alerts = usable && w->alert_status_valid &&
                (status == WEATHER_CURRENT || status == WEATHER_CACHED);
  uint32_t c = UI_MUTED;
  if (alerts && w->alert_count) {
    snprintf(value, sizeof(value), "%u%s", w->alert_count,
             status == WEATHER_CACHED ? " cached" : " active");
    c = UI_EDITORIAL_DANGER;
  } else if (alerts && status == WEATHER_CURRENT) {
    snprintf(value, sizeof(value), "None");
    c = UI_MINT;
  } else
    snprintf(value, sizeof(value), "%s",
             status == WEATHER_CACHED ? "Status cached" : "Unavailable");
  font(view.values[0][3], strlen(value) > 9 ? &mc_body : &mc_summary, 490, 1);
  set(view.values[0][3], value);
  color(view.values[0][3], c);
}
