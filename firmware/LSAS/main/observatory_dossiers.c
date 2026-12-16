#include "observatory_dossiers.h"
#include "aircraft_art.h"
#include "editorial_widgets.h"
#include "recovery_art.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static lv_obj_t *scrim(void) {
  lv_obj_t *p = ed_box(lv_layer_top(), 0, 0, 1024, 600);
  ed_page(p);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  return p;
}
static lv_obj_t *action(lv_obj_t *p, const char *s, int x, int y, int w,
                        lv_event_cb_t cb, void *data, uint32_t color) {
  lv_obj_t *o = ed_button(p, s ? s : "", x, y, w, 48, NULL, NULL);
  if (s && !strcmp(s, LV_SYMBOL_CLOSE)) {
    lv_obj_add_flag(lv_obj_get_child(o, 0), LV_OBJ_FLAG_HIDDEN);
    ui_icon(o, UI_ICON_CLOSE, 10, 10, 28, color);
  }
  if (cb)
    lv_obj_add_event_cb(o, cb, LV_EVENT_PRESSED, data);
  return o;
}
static void fit_value(lv_obj_t *o, const char *text) {
  lv_label_set_text(o, text);
  ed_fit(o);
}
static int detail(lv_obj_t *p, const char *caption, const char *value, int y,
                  uint32_t color) {
  ed_text(p, caption, UI_TYPE_BODY, UI_MUTED, 0, y, 128, 25);
  lv_obj_t *t = ed_text(p, value, UI_TYPE_BODY, color, 140, y, 266, 0);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  lv_obj_update_layout(t);
  int h = lv_obj_get_height(t);
  return y + (h > 25 ? h : 25) + 4;
}
void aircraft_dossier_route(aircraft_dossier_t *v, const char *airline,
                            const char *route, const char *cities) {
  lv_label_set_text(v->airline, airline);
  lv_label_set_text(v->route, route);
  bool secondary = !route || !strstr(route, "  >  ");
  ui_text_fit(v->route, secondary ? UI_TYPE_CAPTION : UI_TYPE_METRIC);
  lv_obj_set_style_text_color(v->route, lv_color_hex(secondary ? UI_MUTED : UI_AMBER), 0);
  lv_label_set_text(v->cities, cities);
}
void aircraft_dossier_create(aircraft_dossier_t *v, const aircraft_target_t *t,
                             const char *identity, const char *motion,
                             lv_event_cb_t close, lv_event_cb_t favorite,
                             lv_event_cb_t track, size_t index) {
  memset(v, 0, sizeof(*v));
  v->root = scrim();
  v->card = v->root;
  lv_obj_t *wifi = ed_header(v->card, "Aircraft Profile & Status", NULL, NULL);
  lv_obj_set_x(lv_obj_get_parent(wifi), 910);
  v->close = action(v->card, LV_SYMBOL_CLOSE, 962, 3, 48, close, NULL, UI_TEXT);
  v->track = action(v->card, "Track", 822, 3, 82, track,
                    (void *)(uintptr_t)index, UI_TEXT);
  lv_obj_set_style_bg_color(v->track, lv_color_hex(UI_CONTROL_SURFACE), 0);
  lv_obj_set_style_bg_opa(v->track, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v->track, 10, 0);
  if (t->hex[0])
    v->favorite = action(v->card, NULL, 766, 3, 48, favorite,
                         (void *)(uintptr_t)index, UI_AMBER);
  lv_obj_t *id =
      ed_text(v->card, identity, UI_TYPE_HERO, UI_TEXT, 24, 65, 580, 61);
  ed_identity(id);
  char text[180];
  snprintf(text, sizeof(text), "%s · %s",
           t->registration[0] ? t->registration : "Registration unknown",
           t->type[0] ? t->type : "Type unknown");
  ed_text(v->card, text, UI_TYPE_SECTION, UI_MUTED, 24, 127, 580, 31);
  uint32_t state = !strcmp(motion, "EMERGENCY") ? 0xD7847C
                   : t->on_ground               ? UI_AMBER
                                                : UI_MINT;
  ed_text(v->card, motion, UI_TYPE_SECTION, state, 24, 166, 580, 31);
  aircraft_art_family_t family = aircraft_art_classify(t->type, t->description);
  snprintf(text, sizeof(text), "aircraft_%u", (unsigned)family);
  recovery_art_place(v->card, text, 24, 136, 580, 169);
  ed_center(ed_text(v->card, aircraft_art_family_name(family), UI_TYPE_SMALL,
                    UI_MUTED, 24, 310, 580, 20));
  v->airline = ed_text(v->card, "", UI_TYPE_BODY, UI_MUTED, 24, 333, 580, 25);
  ed_center(v->airline);
  v->route = ed_text(v->card, "", UI_TYPE_METRIC, UI_AMBER, 24, 354, 580, 48);
  ed_center(v->route);
  v->cities = ed_text(v->card, "", UI_TYPE_BODY, UI_MUTED, 24, 400, 580, 26);
  ed_center(v->cities);
  editorial_rule(v->card, 624, 68, 1, 368);
  ed_text(v->card, "Flight details", UI_TYPE_PAGE, UI_TEXT, 650, 68, 352, 36);
  v->details = ed_box(v->card, 650, 120, 352, 314);
  lv_obj_add_flag(v->details, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(v->details, LV_DIR_VER);
  const char *captions[] = {"Operator",     "Registration", "Range",
                            "Bearing",      "Position",     "Squawk",
                            "Last position"};
  char fields[7][128];
  snprintf(fields[0], 128, "%s",
           t->operator_name[0] ? t->operator_name : "Unknown");
  snprintf(fields[1], 128, "%s", t->registration[0] ? t->registration : "--");
  snprintf(fields[2], 128, t->position_valid ? "%.1f NM" : "--",
           t->distance_nm);
  snprintf(fields[3], 128, t->position_valid ? "%03.0f°" : "--",
           t->bearing_degrees);
  snprintf(fields[4], 128, t->position_valid ? "%.4f, %.4f" : "--", t->latitude,
           t->longitude);
  snprintf(fields[5], 128, "%s", t->squawk[0] ? t->squawk : "--");
  snprintf(fields[6], 128, t->position_age_valid ? "%.0f sec" : "Unknown",
           t->seen_seconds);
  int y = 0;
  for (unsigned i = 0; i < 7; i++) {
    ed_text(v->details, captions[i], UI_TYPE_BODY, UI_MUTED, 0, y, 128, 25);
    lv_obj_t *value =
        ed_text(v->details, fields[i], UI_TYPE_BODY, UI_TEXT, 134, y, 218, 0);
    lv_label_set_long_mode(value, LV_LABEL_LONG_WRAP);
    lv_obj_update_layout(value);
    y += LV_MAX(28, lv_obj_get_height(value)) + 7;
  }
  editorial_rule(v->card, 22, 424, 980, 1);
  const char *names[] = {"ALTITUDE", "GROUND SPEED", "COURSE", "VERTICAL RATE"},
             *units[] = {"ft", "kt", "", "ft/min"};
  for (unsigned i = 0; i < 4; i++) {
    ui_metric_t m = ed_metric(v->card, 24 + i * 245, 436, 235, 124, names[i],
                              "--", units[i], "",
                              i == 1   ? UI_AMBER
                              : i == 3 ? state
                                       : UI_TEXT,
                              false);
    v->values[i] = m.value;
    if (i)
      editorial_rule(v->card, 16 + i * 245, 436, 1, 124);
    if (i == 0) {
      if (t->on_ground)
        snprintf(text, sizeof(text), "GROUND");
      else if (t->altitude_valid)
        snprintf(text, sizeof(text), "%.0f", t->altitude_feet);
      else
        strcpy(text, "--");
    } else if (i == 1)
      snprintf(text, sizeof(text), t->speed_valid ? "%.0f" : "--",
               t->ground_speed_knots);
    else if (i == 2)
      snprintf(text, sizeof(text), t->course_valid ? "%03.0f°" : "--",
               t->track_degrees);
    else if (t->vertical_rate_valid)
      snprintf(text, sizeof(text), "%+ld", (long)t->vertical_rate_fpm);
    else
      strcpy(text, "--");
    fit_value(v->values[i], text);
  }
  editorial_rule(v->card, 22, 568, 980, 1);
  ed_text(v->card, "ADS-B observation  ·  Identity and route may be older",
          UI_TYPE_SMALL, UI_MUTED, 24, 578, 978, 20);
}
static int reference_text(lv_obj_t *p, const char *text, int y,
                          ui_type_role_t role, uint32_t color) {
  lv_obj_t *o = ed_text(p, text, role, color, 0, y, lv_obj_get_style_width(p, 0) - 4, 0);
  lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_line_space(o, 3, 0);
  lv_obj_update_layout(o);
  return y + lv_obj_get_height(o) + 4;
}
void satellite_dossier_create(satellite_dossier_t *v,
                              const satellite_record_t *sat,
                              const satellite_radio_profile_t *profile,
                              lv_event_cb_t close) {
  memset(v, 0, sizeof(*v));
  v->root = scrim();
  v->card = v->root;
  lv_obj_t *w = ed_header(v->card, "Satellite Profile & Status", NULL, NULL);
  lv_obj_set_x(lv_obj_get_parent(w), 910);
  v->close = action(v->card, LV_SYMBOL_CLOSE, 962, 5, 48, close, NULL, UI_TEXT);
  lv_obj_t *name =
      ed_text(v->card, sat->name, UI_TYPE_HERO, UI_TEXT, 24, 53, 590, 61);
  ed_identity(name);
  char text[200];
  snprintf(text, sizeof(text), "NORAD %lu · %s",
           (unsigned long)sat->catalog_number,
           profile ? profile->role : "Radio reference unavailable");
  ed_text(v->card, text, UI_TYPE_BODY, UI_MUTED, 24, 109, 590, 26);
  v->dot = ed_box(v->card, 25, 146, 12, 12);
  lv_obj_set_style_radius(v->dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(v->dot, LV_OPA_COVER, 0);
  v->status = ed_text(v->card, "", UI_TYPE_SECTION, UI_MINT, 47, 137, 555, 27);

  recovery_art_place(v->card,
                     sat->catalog_number == 25544 ? "satellite_iss"
                                                  : "satellite_generic",
                     24, 158, 610, 255);
  editorial_rule(v->card, 22, 423, 980, 1);
  ed_text(v->card, "Pointing", UI_TYPE_SECTION, UI_TEXT, 24, 433, 470, 30);
  ed_text(v->card, "Predicted pass · Local time", UI_TYPE_SECTION, UI_TEXT, 522,
          433, 480, 30);
  const char *point_names[] = {"AZIMUTH", "ELEVATION", "RANGE"};
  for (unsigned i = 0; i < 3; i++) {
    ui_metric_t m = ed_metric(v->card, 24 + i * 157, 470, 151, 78,
                              point_names[i], "--", "", "", UI_MINT, false);
    v->pointing[i] = m.value;
    if(i==2) {
      lv_obj_set_height(m.root,86);
      lv_obj_t *area=lv_obj_get_parent(m.value);lv_obj_set_y(area,25);lv_obj_set_height(area,40);
      v->range_unit=ed_text(m.root,"km",UI_TYPE_SMALL,UI_MINT,0,67,151,18);ed_center(v->range_unit);
    }
    if (i)
      editorial_rule(v->card, 16 + i * 157, 478, 1, 61);
  }
  const char *pass_names[] = {"AOS", "Peak", "LOS", "Duration"};
  for (unsigned i = 0; i < 4; i++) {
    int x = 522 + i * 120;
    ed_center(ed_text(v->card, pass_names[i], UI_TYPE_BODY, UI_MUTED, x, 477,
                      116, 26));
    v->pass[i] = ed_text(v->card, "--", UI_TYPE_BODY, UI_MINT, x, 511, 116, 27);
    ed_center(v->pass[i]);
    if (i)
      editorial_rule(v->card, x - 5, 476, 1, 64);
  }
  ed_text(v->card, "Radio reference", UI_TYPE_PAGE, UI_TEXT, 674, 60, 328, 36);
  snprintf(text, sizeof(text), "%s · Nominal frequencies",
           profile ? profile->source : "Unknown source");
  ed_text(v->card, text, UI_TYPE_BODY, UI_MUTED, 674, 95, 328, 30);
  v->radio_scroll = ed_box(v->card, 674, 128, 328, 281);
  ed_scrollable(v->radio_scroll);
  int y = 0;
  const char *start =
      profile ? profile->radio
              : "No verified radio information is stored for this satellite.";
  while (*start) {
    const char *end = strchr(start, '\n');
    size_t n = end ? (size_t)(end - start) : strlen(start);
    if (n) {
      char line[256];
      if (n >= sizeof(line))
        n = sizeof(line) - 1;
      memcpy(line, start, n);
      line[n] = 0;
      bool frequency = (*line >= '0' && *line <= '9') ||
                       !strncmp(line, "UP ", 3) || !strncmp(line, "DOWN ", 5);
      y = reference_text(v->radio_scroll, line, y,
                         frequency ? UI_TYPE_BODY : UI_TYPE_SECTION,
                         frequency ? UI_AMBER : UI_TEXT);
    } else
      y += 6;
    if (!end)
      break;
    start = end + 1;
  }
  y = reference_text(
      v->radio_scroll,
      profile ? profile->notes
              : "Consult the satellite operator for radio information.",
      y + 8, UI_TYPE_BODY, UI_MUTED);
  reference_text(v->radio_scroll,
                 "AOS = rise / LOS = set\nAZ = direction / EL = height above "
                 "horizon.\nNo live transmitter status or radio control.",
                 y + 12, UI_TYPE_CAPTION, UI_MUTED);
  editorial_rule(v->card, 646, 62, 1, 347);
  editorial_rule(v->card, 22, 558, 980, 1);
  ed_text(v->card, "Adjust nominal frequencies for Doppler", UI_TYPE_SMALL,
          UI_MUTED, 25, 576, 530, 20);
  v->age = ed_text(v->card, "", UI_TYPE_SMALL, UI_MUTED, 590, 576, 410, 20);
  lv_obj_set_style_text_align(v->age, LV_TEXT_ALIGN_RIGHT, 0);
}
/* Keep the weekday and meridiem supplied by the controller, without padding. */
static void compact_pass_time(char *out, size_t size, const char *input) {
  size_t n = 0;
  for (const char *p = input ? input : "--"; *p && n + 1 < size; p++) {
    if (*p == ' ' && ((p[1] == 'A' || p[1] == 'P') && p[2] == 'M'))
      continue;
    if (*p == '0' && p > input && p[-1] == ' ' && p[1] >= '1' && p[1] <= '9')
      continue;
    out[n++] = *p;
  }
  out[n] = 0;
}
void satellite_dossier_update(satellite_dossier_t *v,
                              const satellite_record_t *sat, bool available,
                              bool active, int64_t age, const char *aos,
                              const char *peak, const char *los) {
  uint32_t color = !available ? 0xFF5263 : active ? UI_MINT : UI_AMBER;
  lv_label_set_text(v->status, !available ? "ORBIT UNAVAILABLE"
                               : active   ? "ABOVE HORIZON"
                                          : "BELOW HORIZON");
  lv_obj_set_style_text_color(v->status, lv_color_hex(color), 0);
  if (!lv_color_eq(lv_obj_get_style_bg_color(v->dot, 0), lv_color_hex(color)))
    lv_obj_set_style_bg_color(v->dot, lv_color_hex(color), 0);
  char text[100];
  snprintf(text, sizeof(text), "Orbit sample %lld sec old",
           (long long)(age < 0 ? 0 : age));
  lv_label_set_text(v->age, text);
  for (unsigned i = 0; i < 3; i++) {
    snprintf(text, sizeof(text), "--");
    if (available && sat) {
      if (i == 0 && isfinite(sat->azimuth))
        snprintf(text, sizeof(text), "%03.0f°", sat->azimuth);
      if (i == 1 && isfinite(sat->elevation))
        snprintf(text, sizeof(text), "%.0f°", sat->elevation);
      if (i == 2 && isfinite(sat->range_km) && sat->range_km > 0)
        snprintf(text, sizeof(text), "%.0f", sat->range_km);
    }
    fit_value(v->pointing[i], text);
  }
  if (available && sat && isfinite(sat->range_km) && sat->range_km > 0)
    lv_obj_remove_flag(v->range_unit, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(v->range_unit, LV_OBJ_FLAG_HIDDEN);
  if (sat && sat->valid) {
    char times[3][48];
    compact_pass_time(times[0], sizeof(times[0]), aos);
    compact_pass_time(times[1], sizeof(times[1]), peak);
    compact_pass_time(times[2], sizeof(times[2]), los);
    lv_label_set_text(v->pass[0], times[0]);
    snprintf(text, sizeof(text), "%s\n%.0f°", times[1], sat->max_elevation);
    lv_label_set_text(v->pass[1], text);
    lv_label_set_text(v->pass[2], times[2]);
    snprintf(text, sizeof(text), "%u MIN",
             sat->los_utc > sat->aos_utc
                 ? (unsigned)((sat->los_utc - sat->aos_utc) / 60)
                 : 0);
    lv_label_set_text(v->pass[3], text);
    for (unsigned i = 0; i < 4; i++) {
      /* Keep the supplied local weekday/time and peak elevation readable. */
      lv_obj_t *label = v->pass[i];
      lv_obj_set_height(label, i == 1 ? 38 : 27);
      if (i == 1) {
        lv_obj_set_style_text_font(label, ui_type_font(UI_TYPE_SMALL), 0);
        continue;
      }
      const lv_font_t *font = ui_type_font(UI_TYPE_BODY);
      lv_point_t size;
      lv_text_get_size(&size, lv_label_get_text(label), font, 0, 0,
                       LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      lv_obj_set_style_text_font(label,
          size.x <= 116 ? font : ui_type_font(UI_TYPE_SMALL), 0);
    }
  } else {
    lv_label_set_text(v->pass[0], "No prediction");
    for (unsigned i = 1; i < 4; i++)
      lv_label_set_text(v->pass[i], "--");
  }
}
