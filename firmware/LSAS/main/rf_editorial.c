#include "rf_editorial.h"
#include "editorial_widgets.h"
#include "ham_overview.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "rf_editorial_art.h"
#include "weather_locked_art.h"
#include "weather_locked_fonts.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static struct {
  lv_obj_t *root, *values[8][4], *country, *clock[2], *date, *alert, *badge,
      *badge_text;
  bool current[8];
  lv_event_cb_t alert_callback;
} view;
static const unsigned heroes[8] = {3, 3, 0, 0, 0, 0, 0, 0};
static void set(lv_obj_t *o, const char *s) {
  if (o && strcmp(lv_label_get_text(o), s ? s : ""))
    lv_label_set_text(o, s ? s : "");
}
static void tint(lv_obj_t *o, uint32_t c) {
  if (o && !lv_color_eq(lv_obj_get_style_text_color(o, 0), lv_color_hex(c)))
    lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
}
static void font(lv_obj_t *o, const lv_font_t *f, int baseline) {
  if (lv_obj_get_style_text_font(o, 0) != f)
    lv_obj_set_style_text_font(o, f, 0);
  int y = baseline - f->line_height + f->base_line;
  if (lv_obj_get_y(o) != y)
    lv_obj_set_y(o, y);
  if (lv_obj_get_height(o) != f->line_height)
    lv_obj_set_height(o, f->line_height);
}
static lv_obj_t *label(const char *s, const lv_font_t *f, uint32_t c, int x,
                       int baseline, int width) {
  lv_obj_t *o = lv_label_create(view.root);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, 0);
  lv_obj_set_width(o, width);
  font(o, f, baseline);
  lv_label_set_text(o, s);
  tint(o, c);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static lv_obj_t *art(const lv_image_dsc_t *src, int x, int y, int w, int h) {
  lv_obj_t *o = lv_image_create(view.root);
  lv_obj_remove_style_all(o);
  lv_image_set_src(o, src);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_image_set_inner_align(o, LV_IMAGE_ALIGN_CONTAIN);
  lv_image_set_antialias(o, true);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static int row_baseline(unsigned tile, unsigned row) {
  if (row == heroes[tile])
    return tile < 4 ? 150 : 375;
  if (tile == HAM_CONTACT && row == 1)
    return 397;
  unsigned n = tile == HAM_SOLAR || tile == HAM_BANDS ? row : row - 1;
  if (tile == HAM_CONTACT)
    n = row; /* Grid and Lookup occupy supporting rows 2/3. */
  return tile < 4 ? 206 + n * 25
                  : 429 + (tile == HAM_CONTACT ? (row - 2 + 1) : n) * 25;
}
static void fit(lv_obj_t *o, const char *s, bool hero, int baseline) {
  bool extended = false;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    if (*p >= 128) {
      extended = true;
      break;
    }
  /* The Weather body face is ASCII-scoped. Keep real accented callbook names
   * and country names in the existing Latin-1 editorial face. */
  const lv_font_t *f = hero ? &rf_hero : extended ? &mc_body : &wx_body;
  lv_point_t size;
  int w = lv_obj_get_style_width(o, 0);
  lv_text_get_size(&size, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  if (size.x > w) {
    f = hero ? &mission_header_font : extended ? &mc_body : &wx_small;
    lv_text_get_size(&size, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  }
  if (size.x > w && hero) {
    f = &mission_label_font;
    lv_text_get_size(&size, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > w)
      f = &mission_value_font;
    lv_text_get_size(&size, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > w)
      f = &wx_small;
  }
  font(o, f, baseline);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
}
void rf_editorial_reset(void) { memset(&view, 0, sizeof(view)); }
bool rf_editorial_active(void) { return view.root != NULL; }
void rf_editorial_create(const lv_event_cb_t actions[8], const char *call,
                         const char *grid, lv_event_cb_t menu,
                         lv_event_cb_t settings) {
  rf_editorial_reset();
  view.root = lv_screen_active();
  ui_theme_page(view.root);
  lv_obj_set_style_pad_all(view.root, 0, 0);
  lv_obj_clear_flag(view.root, LV_OBJ_FLAG_SCROLLABLE);
  const int starts[] = {31, 286, 529, 783}, edges[] = {20, 265, 512, 761, 1006};
  for (unsigned i = 0; i < 8; i++)
    editorial_hit(view.root, edges[i % 4], i < 4 ? 65 : 290,
                  edges[i % 4 + 1] - edges[i % 4], i < 4 ? 220 : 228,
                  actions[i]);
  editorial_hit(view.root, 23, 5, 44, 44, menu);
  art(&wx_art_menu, 33, 17, 26, 26);
  editorial_hit(view.root, 970, 5, 44, 44, settings);
  art(&wx_art_wifi, 977, 15, 31, 24);
  label("RF OPERATIONS", &mission_header_font, UI_TEXT, 79, 36, 550);
  view.date = label("Waiting for time", &wx_body, UI_TEXT, 713, 34, 174);
  editorial_rule(view.root, 20, 53, 986, 1);
  editorial_rule(view.root, 20, 286, 986, 1);
  editorial_rule(view.root, 20, 533, 986, 1);
  for (unsigned i = 1; i < 4; i++) {
    editorial_rule(view.root, edges[i], 75, 1, 194);
    editorial_rule(view.root, edges[i], 302, 1, 202);
  }
  const char *names[] = {"Solar Conditions", "Band Activity",
                         "Parks on the Air", "Station Logbook",
                         "Signal Reach",     "Spotting",
                         "Contact Lookup",   "APRS"};
  const lv_image_dsc_t *images[] = {
      &rf_art_solar, &rf_art_bands,    &rf_art_parks,   &rf_art_logbook,
      &rf_art_reach, &rf_art_spotting, &rf_art_contact, &rf_art_aprs};
  const int ix[] = {RF_ART_SOLAR_X,   RF_ART_BANDS_X, RF_ART_PARKS_X,
                    RF_ART_LOGBOOK_X, RF_ART_REACH_X, RF_ART_SPOTTING_X,
                    RF_ART_CONTACT_X, RF_ART_APRS_X};
  const int iy[] = {RF_ART_SOLAR_Y,   RF_ART_BANDS_Y, RF_ART_PARKS_Y,
                    RF_ART_LOGBOOK_Y, RF_ART_REACH_Y, RF_ART_SPOTTING_Y,
                    RF_ART_CONTACT_Y, RF_ART_APRS_Y};
  const int hero_x[] = {119, 363, 628, 869, 119, 363, 603, 866};
  const int cap_x[] = {120, 354, 630, 872, 120, 339, 603, 869};
  const char *cap[] = {"HF OUTLOOK",
                       "REPORTS · LAST HOUR",
                       "ACTIVE SPOTS",
                       "TOTAL QSOs",
                       "UNIQUE RECEIVERS",
                       "REPORTS · LAST 15 MIN",
                       "",
                       "STATIONS"};
  const char *rows[8][4] = {{"SFI", "A-index", "Kp", ""},
                            {"20m", "40m", "80m", ""},
                            {"", "Listed", "Nearest", "Distance"},
                            {"", "Callsigns", "DXCC", "Last QSO"},
                            {"", "Reports", "Farthest", "Bands"},
                            {"", "Stations", "Watches", "Latest"},
                            {"", "", "Grid", "Lookup"},
                            {"", "Mobile", "Last heard", "Source"}};
  const int vx[] = {143, 387, 637, 901, 143, 387, 637, 901};
  for (unsigned i = 0; i < 8; i++) {
    unsigned col = i % 4;
    int end = edges[col + 1] - 9;
    label(names[i], &wx_bold, UI_TEXT, starts[col], i < 4 ? 94 : 321,
          end - starts[col]);
    art(images[i], ix[i], iy[i], images[i]->header.w, images[i]->header.h);
    lv_obj_t *c = label(cap[i], &mission_status_font, UI_MUTED, cap_x[i],
                        i < 4 ? 171 : 397, end - cap_x[i]);
    if (i == HAM_LOGBOOK || i == HAM_APRS)
      lv_obj_set_style_text_letter_space(c, 1, 0);
    for (unsigned r = 0; r < 4; r++) {
      bool hero = r == heroes[i];
      int b = row_baseline(i, r);
      int x = hero ? hero_x[i] : i == HAM_CONTACT && r == 1 ? cap_x[i] : vx[i];
      view.values[i][r] = label("--", hero ? &rf_hero : &wx_body,
                                hero                         ? UI_TEXT
                                : i == HAM_CONTACT && r == 1 ? UI_MUTED
                                                             : UI_AMBER,
                                x, b, end - x);
      if (i == HAM_CONTACT && hero)
        lv_obj_set_width(view.values[i][r], 158);
      if (!hero && !(i == HAM_CONTACT && r == 1))
        label(rows[i][r], &wx_body, UI_MUTED, starts[col] + 3, b,
              vx[i] - starts[col] - 8);
    }
  }
  label("Country", &wx_body, UI_MUTED, 532, 429, 100);
  view.country = label("--", &wx_body, UI_AMBER, 637, 429, 115);
  view.alert = editorial_hit(view.root,898,3,64,48,NULL);
  /* The traced bitmap had clipped/disconnected right-hand artwork. Use the
   * canonical native bell with explicit room for its lower stroke/clapper. */
  lv_obj_t *bell=ui_icon(view.alert,UI_ICON_BELL,9,6,28,UI_TEXT);lv_obj_set_height(bell,34);
  view.badge = lv_obj_create(view.alert);
  lv_obj_remove_style_all(view.badge);
  lv_obj_set_pos(view.badge,43,0);
  lv_obj_set_size(view.badge, 20, 20);
  lv_obj_set_style_radius(view.badge, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(view.badge, lv_color_hex(UI_AMBER), 0);
  lv_obj_set_style_bg_opa(view.badge, LV_OPA_COVER, 0);
  lv_obj_clear_flag(view.badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                                    LV_OBJ_FLAG_EVENT_BUBBLE);
  view.badge_text = lv_label_create(view.badge);
  lv_obj_remove_style_all(view.badge_text);
  lv_obj_set_style_text_font(view.badge_text, &wx_caption, 0);
  lv_obj_set_style_text_color(view.badge_text,
                              lv_color_hex(UI_EDITORIAL_BACKGROUND), 0);
  lv_label_set_text(view.badge_text, "");
  lv_obj_center(view.badge_text);
  lv_obj_clear_flag(view.badge_text, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(view.badge, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *local_label = label("LOCAL", &mc_body, UI_MUTED, 23, 565, 78);
  lv_obj_set_style_text_letter_space(local_label, 2, 0);
  view.clock[0] =
      label("--:--:--", &mission_clock_font, UI_TEXT, 103, 565, 150);
  lv_obj_t *utc_label = label("UTC", &mc_body, UI_MUTED, 846, 565, 50);
  lv_obj_set_style_text_letter_space(utc_label, 2, 0);
  view.clock[1] =
      label("--:--:--", &mission_clock_font, UI_TEXT, 899, 565, 104);
  lv_obj_set_style_text_align(view.clock[1], LV_TEXT_ALIGN_RIGHT, 0);
  char station[96];
  snprintf(station, sizeof(station), "%s • %s",
           call && call[0] ? call : "SET CALLSIGN",
           grid && grid[0] ? grid : "SET GRID");
  lv_obj_t *o = label(station, &mission_footer_font, UI_TEXT, 271, 565, 484);
  lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_letter_space(o, 2, 0);
  lv_point_t extent;
  lv_text_get_size(&extent, station, &mission_footer_font, 2, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  if (extent.x > 484)
    font(o, &mission_value_font, 565);
}
void rf_editorial_clock(const char *local, const char *date, const char *utc) {
  if (!view.root)
    return;
  set(view.clock[0], local);
  set(view.clock[1], utc);
  set(view.date, date);
  fit(view.date, date, false, 34);
}
void rf_editorial_status(unsigned tile, const char *s) {
  if (tile < 8)
    view.current[tile] = s && (!strcmp(s, "LIVE") || !strcmp(s, "CURRENT") ||
                               !strcmp(s, "LOCAL") || !strcmp(s, "CONNECTED"));
}
void rf_editorial_row(unsigned tile, unsigned row, const char *value,
                      uint32_t semantic) {
  if (tile >= 8 || row >= 4 || !view.values[tile][row])
    return;
  char grouped[96];
  const char *s = value && value[0] ? value : "--";
  bool hero = row == heroes[tile];
  if (hero && tile != HAM_SOLAR && tile != HAM_CONTACT) {
    size_t n = strlen(s);
    bool numeric = n < 24 && n > 3;
    for (size_t i = 0; i < n; i++)
      if (!isdigit((unsigned char)s[i]))
        numeric = false;
    if (numeric) {
      unsigned j = 0;
      for (size_t i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0)
          grouped[j++] = ',';
        grouped[j++] = s[i];
      }
      grouped[j] = 0;
      s = grouped;
    }
  }
  if (tile == HAM_REACH && row == 2) {
    size_t n = 0;
    while (isdigit((unsigned char)s[n]))
      n++;
    if (n > 3 && strlen(s) < 60) {
      unsigned j = 0;
      for (size_t i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0)
          grouped[j++] = ',';
        grouped[j++] = s[i];
      }
      snprintf(grouped + j, sizeof(grouped) - j, "%s", s + n);
      s = grouped;
    }
  }
  lv_obj_t *o = view.values[tile][row];
  set(o, s);
  fit(o, s, hero, row_baseline(tile, row));
  uint32_t c = hero                              ? UI_TEXT
               : tile == HAM_CONTACT && row == 1 ? UI_MUTED
                                                 : UI_AMBER;
  if (tile == HAM_SOLAR && hero)
    c = !view.current[tile] ? UI_MUTED
        : semantic == 0x39D98A || semantic == 0x14EF70 || semantic == UI_MINT
            ? UI_MINT
        : !strcmp(s, "POOR") ? UI_EDITORIAL_DANGER
                             : UI_AMBER;
  if (tile == HAM_CONTACT && row == 3)
    c = !strcmp(s, "FOUND") || !strcmp(s, "READY") || !strcmp(s, "Ready")
            ? UI_MINT
            : UI_MUTED;
  tint(o, c);
}
void rf_editorial_clear(unsigned tile) {
  if (tile >= 8)
    return;
  view.current[tile] = false;
  for (unsigned r = 0; r < 4; r++)
    rf_editorial_row(tile, r, "--", UI_MUTED);
  if (tile == HAM_CONTACT)
    set(view.country, "--");
}
void rf_editorial_contact_country(const char *country) {
  if (!view.root)
    return;
  const char *s = country && country[0] ? country : "--";
  set(view.country, s);
  fit(view.country, s, false, 429);
}
void rf_editorial_alert_action(lv_event_cb_t cb) {
  if (!view.alert)
    return;
  if (view.alert_callback)
    lv_obj_remove_event_cb(view.alert, view.alert_callback);
  view.alert_callback = cb;
  if (cb)
    lv_obj_add_event_cb(view.alert, cb, LV_EVENT_SHORT_CLICKED, NULL);
}
void rf_editorial_alerts(unsigned count, bool available) {
  if (!view.root)
    return;
  if (!available || !count) {
    lv_obj_add_flag(view.badge, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  char s[8];
  if (count > 99)
    snprintf(s, sizeof(s), "99+");
  else
    snprintf(s, sizeof(s), "%u", count);
  set(view.badge_text, s);
  lv_point_t extent;lv_text_get_size(&extent,s,&wx_caption,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  int width=extent.x+10;if(width<20)width=20;if(width>36)width=36;
  lv_obj_set_width(view.badge,width);lv_obj_set_x(view.badge,63-width);
  lv_obj_set_height(view.badge_text,wx_caption.line_height);lv_obj_set_width(view.badge_text,extent.x);
  lv_obj_center(view.badge_text);
  lv_obj_remove_flag(view.badge, LV_OBJ_FLAG_HIDDEN);
}
