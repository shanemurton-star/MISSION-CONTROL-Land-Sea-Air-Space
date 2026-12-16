#include "weather_observatory.h"
#include "air_space_style.h"
#include "logbook_types.h"
#include "weather_icons.h"
#include "weather_locked_art.h"
#include "weather_locked_fonts.h"
#include "weather_locked_style.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static lv_obj_t *wx_box(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                           LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
/* Baselines are fixed native-space anchors; font ascent never shifts layout. */
static lv_obj_t *wx_text(lv_obj_t *p, const char *s, const lv_font_t *f,
                         uint32_t color, int x, int baseline, int w,
                         int lines) {
  lv_obj_t *o = lv_label_create(p);
  lv_obj_remove_style_all(o);
  lv_label_set_text(o, s);
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
  lv_obj_set_pos(o, x, baseline - (f->line_height - f->base_line));
  lv_obj_set_size(o, w, f->line_height * lines);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_label_set_long_mode(o, lines > 1 ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
  return o;
}
static void wx_rule(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *o = wx_box(p, x, y, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(WX_RULE), 0);
  lv_obj_set_style_bg_opa(o, 255, 0);
}
static void wx_center(lv_obj_t *o) {
  lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
}
static lv_obj_t *wx_image(lv_obj_t *p, const lv_image_dsc_t *art, int x, int y,
                          int width) {
  lv_obj_t *o = lv_image_create(p);
  lv_image_set_src(o, art);
  lv_obj_set_size(o, width,
                  lround(width * (double)art->header.h / art->header.w));
  lv_image_set_inner_align(o, LV_IMAGE_ALIGN_CONTAIN);
  lv_image_set_antialias(o, true);
  lv_obj_set_pos(o, x, y);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
static lv_obj_t *wx_hit(lv_obj_t *p, int x, int y, int w, int h,
                        lv_event_cb_t cb) {
  lv_obj_t *o = wx_box(p, x, y, w, h);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_outline_color(o, lv_color_hex(WX_POSITIVE),
                                 LV_STATE_FOCUS_KEY);
  lv_obj_set_style_outline_width(o, 1, LV_STATE_FOCUS_KEY);
  if (cb)
    lv_obj_add_event_cb(o, cb, LV_EVENT_SHORT_CLICKED, NULL);
  return o;
}
static void wx_set_art(lv_obj_t *o, const char *condition) {
  const void *art = weather_condition_asset(condition, NULL);
  if (lv_obj_get_style_width(o, 0) == 65) {
    if (art == &wx_art_rain)
      art = &wx_art_rain_forecast;
    lv_obj_set_height(o, art == &wx_art_rain_forecast ? 60 : 52);
  }
  if (lv_image_get_src(o) != art)
    lv_image_set_src(o, art);
}
static void wx_baseline(lv_obj_t *o, const lv_font_t *f, int baseline,
                        int lines) {
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_y(o, baseline - (f->line_height - f->base_line));
  lv_obj_set_height(o, f->line_height * lines);
}
static void sentence(char *out, size_t n, const char *in) {
  size_t i = 0;
  bool first = true;
  for (; in && in[i] && i + 1 < n; i++) {
    out[i] =
        first ? toupper((unsigned char)in[i]) : tolower((unsigned char)in[i]);
    if (isalpha((unsigned char)in[i]))
      first = false;
  }
  out[i] = 0;
}
static void lower(char *out, size_t n, const char *in) {
  size_t i = 0;
  for (; in && in[i] && i + 1 < n; i++)
    out[i] = tolower((unsigned char)in[i]);
  out[i] = 0;
}
static int temperature(float f, bool fahrenheit) {
  return lroundf(fahrenheit ? f : (f - 32.f) / 1.8f);
}

/* Expand saved ZIP labels without changing persisted location or coordinates.
 * Reuse the application's state names; abbreviate only at the measured limit.
 */
static void wx_location_title(const char *saved, char *out, size_t capacity) {
  const char *comma = strrchr(saved, ',');
  snprintf(out, capacity, "%s", saved);
  if (!comma)
    return;
  const char *region = comma + 1;
  while (*region == ' ')
    region++;
  for (unsigned i = 0; i < LOGBOOK_US_STATES; i++) {
    if (strcasecmp(region, logbook_us_state_code(i)) &&
        strcasecmp(region, logbook_us_state_name(i)))
      continue;
    snprintf(out, capacity, "%.*s, %s", (int)(comma - saved), saved,
             logbook_us_state_name(i));
    lv_point_t extent;
    lv_text_get_size(&extent, out, &wx_location, 1, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    if (extent.x > 420)
      snprintf(out, capacity, "%.*s, %s", (int)(comma - saved), saved,
               logbook_us_state_code(i));
    return;
  }
}

void weather_observatory_source(weather_observatory_t *v, const char *text,
                                uint32_t color) {
  bool multi = strchr(text, '\n') != NULL;
  lv_obj_set_y(v->lamp, multi ? 14 : 24);
  lv_point_t status_size;
  lv_text_get_size(&status_size, text, &wx_small, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  const lv_font_t *status_font =
      multi || status_size.x > 112 ? &wx_caption : &wx_small;
  wx_baseline(v->source, status_font, multi ? 22 : 34, multi ? 3 : 1);
  lv_label_set_long_mode(v->source,
                         multi ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
  as_update(v->source, text);
  as_color(v->source, color);
  lv_obj_set_style_bg_color(v->lamp, lv_color_hex(color), 0);
}
void weather_observatory_create(weather_observatory_t *v, const char *location,
                                bool fahrenheit, lv_event_cb_t menu,
                                lv_event_cb_t settings, lv_event_cb_t forecast,
                                lv_event_cb_t alert) {
  memset(v, 0, sizeof(*v));
  (void)settings;
  lv_obj_t *s = lv_screen_active();
  ui_theme_page(s);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_set_style_bg_color(s, lv_color_hex(WX_BACKGROUND), 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  v->root = s;
  v->menu = wx_hit(s, 23, 6, 44, 44, menu);
  wx_image(v->menu, &wx_art_menu, 10, 12, 26);
  lv_obj_t *t = wx_text(s, "WEATHER", &wx_small, WX_PRIMARY, 70, 35, 99, 1);
  lv_obj_set_style_text_letter_space(t, 1, 0);
  wx_rule(s, 175, 13, 1, 31);
  char location_title[128];
  wx_location_title(location, location_title, sizeof(location_title));
  v->location =
      wx_text(s, location_title, &wx_location, WX_PRIMARY, 198, 40, 420, 1);
  lv_obj_set_style_text_letter_space(v->location, 1, 0);
  lv_point_t extent;
  lv_text_get_size(&extent, location_title, &wx_location, 1, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  if (extent.x > 420) {
    wx_baseline(v->location, &wx_bold, 26, 2);
    lv_label_set_long_mode(v->location, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_letter_space(v->location, 0, 0);
    lv_obj_set_height(v->location, 49);
  }
  v->date = wx_text(s, "--", &wx_date, WX_PRIMARY, 639, 35, 181, 1);
  wx_rule(s, 835, 18, 1, 21);
  v->lamp = wx_box(s, 854, 24, 7, 7);
  lv_obj_set_style_radius(v->lamp, LV_RADIUS_CIRCLE, 0);
  lv_obj_add_flag(v->lamp, LV_OBJ_FLAG_HIDDEN);
  v->source =
      wx_text(s, "NWS • Waiting", &wx_small, WX_SECONDARY, 854, 34, 112, 1);
  /* Same indicator-only semantics as the previous Weather header. */
  v->wifi = wx_box(s, 972, 6, 44, 44);
  wx_image(v->wifi, &wx_art_wifi, 3, 12, 29);
  wx_rule(s, 23, 59, 980, 1);
  wx_rule(s, 597, 80, 1, 360);
  v->icons[0] = wx_image(s, &wx_art_unreported, 45, 114, 200);
  v->temperature = wx_text(s, "--", &wx_hero, WX_PRIMARY, 264, 215, 310, 1);
  v->degree = wx_box(s, 440, 107, 36, 36);
  lv_obj_set_style_radius(v->degree, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(v->degree, 8, 0);
  lv_obj_set_style_border_color(v->degree, lv_color_hex(WX_PRIMARY), 0);
  v->unit =
      wx_text(s, fahrenheit ? "F" : "C", &wx_unit, WX_PRIMARY, 484, 155, 52, 1);
  v->condition =
      wx_text(s, "Updating", &wx_condition, WX_PRIMARY, 268, 266, 310, 1);
  lv_obj_set_style_text_letter_space(v->condition, 2, 0);
  wx_image(s, &wx_art_wind, 87, 290, 56);
  wx_image(s, &wx_art_humidity, 290, 290, 34);
  v->aqi_icon = wx_image(s, &wx_art_leaf, 468, 289, 53);
  wx_rule(s, 212, 304, 1, 114);
  wx_rule(s, 400, 304, 1, 114);
  v->wind = wx_text(s, "--", &wx_number, WX_PRIMARY, 61, 384, 80, 1);
  v->wind_unit = wx_text(s, "mph", &wx_wind_unit, WX_PRIMARY, 96, 377, 110, 1);
  v->direction = wx_text(s, "--", &wx_small, WX_SECONDARY, 27, 409, 185, 1);
  wx_center(v->direction);
  lv_obj_set_style_text_letter_space(v->direction, 3, 0);
  v->gust = wx_text(s, "Gust not reported", &wx_caption, WX_SECONDARY, 25, 432,
                    187, 1);
  wx_center(v->gust);
  v->humidity = wx_text(s, "--%", &wx_number, WX_PRIMARY, 230, 385, 165, 1);
  wx_center(v->humidity);
  lv_obj_set_style_text_letter_space(v->humidity, 4, 0);
  t = wx_text(s, "HUMIDITY", &wx_small, WX_SECONDARY, 228, 409, 168, 1);
  wx_center(t);
  lv_obj_set_style_text_letter_space(t, 2, 0);
  v->aqi = wx_text(s, "--", &wx_number, WX_PRIMARY, 414, 385, 164, 1);
  wx_center(v->aqi);
  lv_obj_set_style_text_letter_space(v->aqi, 2, 0);
  t = wx_text(s, "US AQI", &wx_small, WX_SECONDARY, 414, 409, 164, 1);
  wx_center(t);
  lv_obj_set_style_text_letter_space(t, 2, 0);
  v->category =
      wx_text(s, "Unavailable", &wx_bold, WX_SECONDARY, 414, 435, 164, 1);
  wx_center(v->category);
  t = wx_text(s, "Forecast", &wx_forecast, WX_PRIMARY, 631, 99, 363, 1);
  lv_obj_set_style_text_letter_space(t, 2, 0);
  for (int i=0;i<2;i++) {
    v->forecast_rows[i]=wx_box(s,628,116+i*104,366,104);
    v->icons[i+1]=wx_image(v->forecast_rows[i],&wx_art_unreported,15,0,65);
    lv_obj_align(v->icons[i+1],LV_ALIGN_LEFT_MID,15,0);
    lv_obj_t *content=wx_box(v->forecast_rows[i],109,0,257,104);
    lv_obj_set_flex_flow(content,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(content,1,0);
    wx_text(content,i?"Tomorrow":"Today",&wx_bold,WX_PRIMARY,0,0,257,1);
    v->high_low[i]=wx_text(content,"--° / --°",&wx_forecast,WX_WARM,0,0,257,1);
    v->forecast[i]=wx_text(content,"Forecast unavailable",&wx_body,WX_SECONDARY,0,0,257,1);
    if(i)wx_rule(s,628,220,366,1);
  }
  wx_rule(s, 628, 325, 366, 1);
  v->forecast_card = wx_hit(s, 684, 346, 261, 44, forecast);
  lv_obj_set_style_radius(v->forecast_card, 22, 0);
  lv_obj_set_style_bg_color(v->forecast_card, lv_color_hex(WX_PILL), 0);
  lv_obj_set_style_bg_opa(v->forecast_card, 255, 0);
  t = wx_text(v->forecast_card, "12-hour forecast", &wx_bold, WX_PRIMARY, 0, 29,
              261, 1);
  wx_center(t);
  lv_obj_set_style_text_letter_space(t, 1, 0);
  v->alert_control = wx_hit(s, 628, 398, 366, 46, alert);
  v->alert_icon = wx_image(s, &wx_art_bell, 721, 404, 25);
  v->alerts = wx_text(s, "Alert status unavailable", &wx_bold, WX_SECONDARY,
                      761, 425, 234, 1);
  wx_rule(s, 23, 463, 980, 1);
  v->bottom_row=wx_box(s,23,464,980,82);
  wx_image(v->bottom_row,&wx_art_sunrise,8,24,37);
  wx_image(v->bottom_row,&wx_art_sunrise,196,24,37);
  wx_image(v->bottom_row,&wx_art_moon,377,22,27);
  const char *captions[]={"SUNRISE","SUNSET","MOON","PRESSURE","DEW POINT","UV INDEX"};
  const int pos[]={60,249,419,576,735,866},width[]={110,107,151,158,131,114};
  for(int i=0;i<6;i++) {
    lv_obj_t *group=wx_box(v->bottom_row,pos[i],0,width[i],82);
    lv_obj_set_flex_flow(group,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(group,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(group,4,0);
    t=wx_text(group,captions[i],&wx_caption,WX_SECONDARY,0,0,width[i],1);
    lv_obj_set_style_text_letter_space(t,1,0);
    lv_obj_t *value=wx_text(group,"--",i==2?&wx_moon:i==3?&wx_fact:&wx_bold,WX_PRIMARY,0,0,width[i],1);
    if(i>=3){wx_center(t);wx_center(value);}
    if(i<3)v->astronomy[i]=value;else v->environment[i-3]=value;
  }
  const int divisions[] = {196, 382, 598, 757, 889};
  for (int i = 0; i < 5; i++)
    wx_rule(s, divisions[i], 481, 1, 46);
  wx_rule(s, 23, 546, 980, 1);
  t = wx_text(s, "LOCAL", &wx_small, WX_SECONDARY, 23, 575, 65, 1);
  lv_obj_set_style_text_letter_space(t, 1, 0);
  v->local = wx_text(s, "--:--:--", &wx_clock, WX_PRIMARY, 88, 575, 220, 1);
  t = wx_text(s, "UTC", &wx_small, WX_SECONDARY, 878, 575, 41, 1);
  lv_obj_set_style_text_letter_space(t, 1, 0);
  v->utc = wx_text(s, "--:--:--", &wx_utc, WX_PRIMARY, 918, 575, 85, 1);
  lv_obj_set_style_text_align(v->utc, LV_TEXT_ALIGN_RIGHT, 0);
  weather_observatory_source(v, "NWS • Waiting", WX_SECONDARY);
}
void weather_observatory_time(weather_observatory_t *v, const struct tm *local,
                              const struct tm *utc, const char *sunrise,
                              const char *sunset, const char *moon) {
  char text[80], stamp[40];
  strftime(stamp, sizeof(stamp), "%I:%M:%S %p", local);
  char *p = stamp;
  if (*p == '0')
    p++;
  lower(text, sizeof(text), p);
  as_update(v->local, text);
  strftime(text, sizeof(text), "%H:%M:%S", utc);
  as_update(v->utc, text);
  strftime(stamp, sizeof(stamp), "%B", local);
  snprintf(text, sizeof(text), "%s %d, %d", stamp, local->tm_mday,
           local->tm_year + 1900);
  as_update(v->date, text);
  lv_point_t date_size;
  lv_text_get_size(&date_size, text, &wx_date, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  const lv_font_t *date_font = &wx_date;
  if (date_size.x > 181) {
    lv_text_get_size(&date_size, text, &wx_body, 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    date_font = date_size.x <= 181 ? &wx_body : &wx_small;
  }
  wx_baseline(v->date, date_font, 35, 1);
  lower(text, sizeof(text), sunrise);
  as_update(v->astronomy[0], text);
  lower(text, sizeof(text), sunset);
  as_update(v->astronomy[1], text);
  sentence(text, sizeof(text), moon);
  as_update(v->astronomy[2], text);
}
void weather_observatory_data(weather_observatory_t *v,
                              const weather_snapshot_t *w, bool fahrenheit,
                              weather_status_t status) {
  char text[128];
  if (isfinite(w->temperature_f))
    snprintf(text, sizeof(text), "%d",
             temperature(w->temperature_f, fahrenheit));
  else
    snprintf(text, sizeof(text), "--");
  const lv_font_t *hero = strlen(text) > 2 ? &wx_hero_compact : &wx_hero;
  wx_baseline(v->temperature, hero, 215, 1);
  as_update(v->temperature, text);
  as_color(v->temperature, WX_PRIMARY);
  lv_point_t extent;
  lv_text_get_size(&extent, text, hero, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  int end = 264 + extent.x;
  lv_obj_set_pos(v->degree, end, 107);
  as_update(v->unit, fahrenheit ? "F" : "C");
  lv_obj_set_x(v->unit, end + 44);
  const char *condition =
      w->condition[0] ? w->condition : "Condition not reported";
  as_update(v->condition, condition);
  lv_text_get_size(&extent, condition, &wx_condition, 1, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  if (extent.x > 310) {
    lv_point_t wrapped;
    lv_text_get_size(&wrapped, condition, &wx_bold, 0, 0, 310,
                     LV_TEXT_FLAG_NONE);
    bool dense = wrapped.y > 2 * wx_bold.line_height;
    wx_baseline(v->condition, dense ? &wx_small : &wx_bold, dense ? 245 : 252,
                dense ? 3 : 2);
    lv_label_set_long_mode(v->condition, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_letter_space(v->condition, 0, 0);
  } else {
    wx_baseline(v->condition, &wx_condition, 266, 1);
    lv_label_set_long_mode(v->condition, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_letter_space(v->condition, 2, 0);
  }
  lv_image_set_src(v->icons[0], weather_condition_asset(w->condition, w->condition_icon));
  if (isfinite(w->wind_speed_mph) && w->wind_speed_mph >= 0) {
    snprintf(text, sizeof(text), "%.0f", w->wind_speed_mph);
    as_update(v->direction, w->wind_speed_mph < .5 ? "Calm"
                            : w->wind_direction[0] ? w->wind_direction
                                                   : "--");
  } else {
    snprintf(text, sizeof(text), "--");
    as_update(v->direction, "Unavailable");
  }
  as_update(v->wind, text);
  const lv_font_t *wind_font = strlen(text) > 2 ? &wx_forecast : &wx_number;
  wx_baseline(v->wind, wind_font, 384, 1);
  lv_point_t number, unit;
  lv_text_get_size(&number, text, wind_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  lv_text_get_size(&unit, "mph", &wx_wind_unit, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  int start = 120 - (number.x + 5 + unit.x) / 2;
  lv_obj_set_x(v->wind, start);
  lv_obj_set_x(v->wind_unit, start + number.x + 5);
  if (isfinite(w->wind_gust_mph) && w->wind_gust_mph >= 0)
    snprintf(text, sizeof(text), "Gust %.0f mph", w->wind_gust_mph);
  else
    snprintf(text, sizeof(text), "Gust not reported");
  as_update(v->gust, text);
  if (isfinite(w->humidity_percent) && w->humidity_percent >= 0 &&
      w->humidity_percent <= 100)
    snprintf(text, sizeof(text), "%.0f%%", w->humidity_percent);
  else
    snprintf(text, sizeof(text), "--%%");
  as_update(v->humidity, text);
  const char *category = "Unavailable";
  uint32_t aqi_color = WX_SECONDARY;
  if (w->air_quality_valid && w->us_aqi >= 0) {
    snprintf(text, sizeof(text), "%d", w->us_aqi);
    category = "Good";
    aqi_color = WX_POSITIVE;
    if (w->us_aqi > 300) {
      category = "Hazardous";
      aqi_color = WX_DANGER;
    } else if (w->us_aqi > 200) {
      category = "Very unhealthy";
      aqi_color = WX_DANGER;
    } else if (w->us_aqi > 150) {
      category = "Unhealthy";
      aqi_color = WX_DANGER;
    } else if (w->us_aqi > 100) {
      category = "Sensitive groups";
      aqi_color = WX_WARNING;
    } else if (w->us_aqi > 50) {
      category = "Moderate";
      aqi_color = WX_WARM;
    }
  } else
    snprintf(text, sizeof(text), "--");
  as_update(v->aqi, text);
  as_update(v->category, category);
  as_color(v->aqi,
           w->air_quality_valid && w->us_aqi > 100 ? aqi_color : WX_PRIMARY);
  as_color(v->category, aqi_color);
  wx_baseline(v->category, strlen(category) > 11 ? &wx_small : &wx_bold, 435,
              1);
  if (isfinite(w->pressure_in_hg))
    snprintf(text, sizeof(text), "%.2f inHg", w->pressure_in_hg);
  else
    snprintf(text, sizeof(text), "--.-- inHg");
  as_update(v->environment[0], text);
  if (isfinite(w->dew_point_f))
    snprintf(text, sizeof(text), "%d°%c",
             temperature(w->dew_point_f, fahrenheit), fahrenheit ? 'F' : 'C');
  else
    snprintf(text, sizeof(text), "--°%c", fahrenheit ? 'F' : 'C');
  as_update(v->environment[1], text);
  if (isfinite(w->uv_index) && w->uv_index >= 0)
    snprintf(text, sizeof(text), "%.1f", w->uv_index);
  else
    snprintf(text, sizeof(text), "--");
  as_update(v->environment[2], text);
  for (int i = 0; i < 2; i++) {
    char hi[12] = "--", lo[12] = "--";
    bool hv = i ? w->has_tomorrow_high : w->has_today_high,
         lv = i ? w->has_tomorrow_low : w->has_today_low;
    int h = i ? w->tomorrow_high_f : w->today_high_f,
        l = i ? w->tomorrow_low_f : w->today_low_f;
    if (hv)
      snprintf(hi, sizeof(hi), "%d", temperature(h, fahrenheit));
    if (lv)
      snprintf(lo, sizeof(lo), "%d", temperature(l, fahrenheit));
    snprintf(text, sizeof(text), "%s° / %s°", hi, lo);
    as_update(v->high_low[i], text);
    as_update(v->forecast[i],
              i ? (w->tomorrow_condition[0] ? w->tomorrow_condition
                                            : "Forecast unavailable")
                : (w->today_condition[0] ? w->today_condition
                                         : "Forecast unavailable"));
    lv_point_t forecast_extent;
    lv_text_get_size(&forecast_extent, lv_label_get_text(v->forecast[i]),
                     &wx_body, 0, 0, 257, LV_TEXT_FLAG_NONE);
    bool compact=forecast_extent.y>2*wx_body.line_height;
    const lv_font_t *f=compact?&wx_small:&wx_body;
    lv_obj_set_style_text_font(v->forecast[i],f,0);
    lv_label_set_long_mode(v->forecast[i],LV_LABEL_LONG_WRAP);
    lv_text_get_size(&forecast_extent,lv_label_get_text(v->forecast[i]),f,0,0,257,LV_TEXT_FLAG_NONE);
    lv_obj_set_height(v->forecast[i],LV_MIN(forecast_extent.y,2*f->line_height));
    wx_set_art(v->icons[i + 1], i ? w->tomorrow_condition : w->today_condition);
  }
  weather_observatory_alerts(v, w, status);
}
void weather_observatory_alerts(weather_observatory_t *v,
                                const weather_snapshot_t *w,
                                weather_status_t status) {
  char text[128];
  uint32_t color = WX_SECONDARY;
  bool usable = w && w->alert_status_valid &&
                (status == WEATHER_CURRENT || status == WEATHER_CACHED);
  if (usable && w->alert_count) {
    snprintf(text, sizeof(text), "%s%s%s",
             status == WEATHER_CACHED ? "Cached alert: " : "", w->alert,
             w->alert_count > 1 ? " (+ more)" : "");
    color = WX_DANGER;
    wx_baseline(v->alerts, &wx_small, 414, 2);
    lv_label_set_long_mode(v->alerts, LV_LABEL_LONG_DOT);
  } else if (usable && status == WEATHER_CURRENT) {
    snprintf(text, sizeof(text), "No active alerts");
    color = WX_POSITIVE;
    wx_baseline(v->alerts, &wx_bold, 425, 1);
  } else {
    snprintf(text, sizeof(text),
             status == WEATHER_CACHED ? "Alert status cached"
                                      : "Alert status unavailable");
    wx_baseline(v->alerts, &wx_small, 425, 1);
  }
  as_update(v->alerts, text);
  /* Center the bell + actual text together on the forecast pill's center. */
  lv_point_t label_size;
  lv_text_get_size(&label_size, text, lv_obj_get_style_text_font(v->alerts, 0),
                   0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  int text_width = label_size.x > 310 ? 310 : label_size.x;
  int left = 684 + (261 - (25 + 12 + text_width)) / 2;
  lv_obj_set_x(v->alert_icon, left);
  lv_obj_set_x(v->alerts, left + 37);
  lv_obj_set_width(v->alerts, text_width);
  as_color(v->alerts, color);
  lv_obj_set_style_image_recolor(v->alert_icon, lv_color_hex(color), 0);
  lv_obj_set_style_image_recolor_opa(v->alert_icon, 255, 0);
  if (usable && w->alert_count)
    lv_obj_remove_state(v->alert_control, LV_STATE_DISABLED);
  else
    lv_obj_add_state(v->alert_control, LV_STATE_DISABLED);
}

static void centered(lv_obj_t *o) { wx_center(o); }
typedef struct {
  unsigned count;
  lv_point_precise_t points[WEATHER_MAX_HOURLY];
  int baseline;
} forecast_plot_t;
static void forecast_plot_delete(lv_event_t *e) {
  lv_free(lv_event_get_user_data(e));
}
static void forecast_plot_draw(lv_event_t *e) {
  forecast_plot_t *p = lv_event_get_user_data(e);
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target_obj(e), &a);
  lv_layer_t *l = lv_event_get_layer(e);
  for (unsigned i = 1; i < p->count; i++) {
    lv_point_precise_t u = p->points[i - 1], v = p->points[i];
    u.x += a.x1;
    u.y += a.y1;
    v.x += a.x1;
    v.y += a.y1;
    lv_draw_triangle_dsc_t t;
    lv_draw_triangle_dsc_init(&t);
    t.color = lv_color_hex(AS_CYAN);
    t.opa = 30;
    t.p[0] = u;
    t.p[1] = v;
    t.p[2] = (lv_point_precise_t){u.x, a.y1 + p->baseline};
    lv_draw_triangle(l, &t);
    t.p[0] = v;
    t.p[1] = (lv_point_precise_t){v.x, a.y1 + p->baseline};
    lv_draw_triangle(l, &t);
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(AS_MINT);
    d.width = 3;
    d.p1 = u;
    d.p2 = v;
    lv_draw_line(l, &d);
  }
  for (unsigned i = 0; i < p->count; i++) {
    lv_point_precise_t v = p->points[i];
    lv_area_t area = {a.x1 + (int)v.x - 4, a.y1 + (int)v.y - 4,
                      a.x1 + (int)v.x + 4, a.y1 + (int)v.y + 4};
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(AS_MINT);
    d.bg_opa = LV_OPA_COVER;
    d.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(l, &d, &area);
  }
}
void forecast_observatory_create(const weather_snapshot_t *w, bool fahrenheit,
                                 const char *location, const char *source,
                                 lv_event_cb_t menu, lv_event_cb_t settings,
                                 lv_event_cb_t close) {
  lv_obj_t *caption = as_header("NEXT 12 HOURS", menu, settings);
  as_update(caption, location);
  lv_obj_set_width(caption, 540);
  as_text(lv_screen_active(), source, &lv_font_montserrat_14, AS_MUTED, 632, 1,
          226, 54);
  lv_obj_t *b = as_box(lv_screen_active(), 872, 2, 54, 48, true);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *t = as_text(b, LV_SYMBOL_CLOSE, &lv_font_montserrat_24, AS_WHITE, 0,
                        0, 40, 34);
  lv_obj_center(t);
  lv_obj_add_event_cb(b, close, LV_EVENT_PRESSED, NULL);
  lv_obj_t *card = as_box(lv_screen_active(), 0, 76, 1000, 444, true);
  char text[96];
  snprintf(text, sizeof(text), "HOURLY TEMPERATURE TREND (°%c)",
           fahrenheit ? 'F' : 'C');
  as_text(card, text, &lv_font_montserrat_24, AS_WHITE, 16, 8, 968, 34);
  size_t count = w ? w->hourly_count : 0;
  if (count > WEATHER_MAX_HOURLY)
    count = WEATHER_MAX_HOURLY;
  if (!count) {
    as_text(card, "HOURLY FORECAST IS UPDATING", &lv_font_montserrat_20,
            AS_AMBER, 220, 180, 600, 40);
    return;
  }
  const int left = 92, width = 896;
  int centers[WEATHER_MAX_HOURLY];
  int cell = width / count, wind_height = 56;
  for (unsigned i = 0; i < count; i++) {
    lv_point_t size;
    lv_text_get_size(&size, w->hourly[i].wind[0] ? w->hourly[i].wind : "CALM",
                     &lv_font_montserrat_14, 0, 0, cell - 4, LV_TEXT_FLAG_NONE);
    if (size.y > wind_height)
      wind_height = size.y;
  }
  /* Give literal wind ranges enough lines, borrowing only the space required
   * from the chart. Do not parse a speed or discard the provider's wording. */
  int extra = wind_height - 56, baseline = 324 - extra, cold_y = 290 - extra;
  int lo = w->hourly[0].temperature_f, hi = lo;
  for (unsigned i = 0; i < count; i++) {
    int val = w->hourly[i].temperature_f;
    if (val < lo)
      lo = val;
    if (val > hi)
      hi = val;
    centers[i] = left + (int)((2 * i + 1) * width / (2 * count));
  }
  for (unsigned i = 0; i <= count; i++)
    as_graphic_rule(card, left + i * width / count, 48, 1, 390);
  as_graphic_rule(card, 1, baseline, 998, 1);
  as_graphic_rule(card, 1, baseline + 50, 998, 1);
  as_text(card, "PRECIP\nCHANCE %", &lv_font_montserrat_14, AS_MUTED, 10,
          baseline + 7, 78, 40);
  as_text(card, "WIND\nFORECAST", &lv_font_montserrat_14, AS_MUTED, 10,
          baseline + 66, 78, 40);
  forecast_plot_t *plot = lv_malloc(sizeof(*plot));
  if (plot) {
    memset(plot, 0, sizeof(*plot));
    plot->count = count;
    plot->baseline = baseline - 140;
    lv_obj_t *drawing =
        as_box(card, left, 140, width, baseline - 140 + 1, false);
    lv_obj_add_event_cb(drawing, forecast_plot_draw, LV_EVENT_DRAW_MAIN, plot);
    lv_obj_add_event_cb(drawing, forecast_plot_delete, LV_EVENT_DELETE, plot);
  }
  for (unsigned i = 0; i < count; i++) {
    const weather_hour_t *h = &w->hourly[i];
    int x = centers[i];
    int hour = 0;
    if (strlen(h->time) >= 13)
      hour = (h->time[11] - '0') * 10 + h->time[12] - '0';
    snprintf(text, sizeof(text), "%d%s", hour % 12 ? hour % 12 : 12,
             hour >= 12 ? "PM" : "AM");
    t = as_text(card, text, &lv_font_montserrat_20, AS_MUTED, x - cell / 2 + 2,
                46, cell - 4, 30);
    centered(t);
    lv_obj_t *icon = weather_icon_create(card, h->condition);
    lv_obj_set_pos(icon, x - 32, 78);
    lv_image_set_scale(icon, 180);
    float f = hi == lo ? 0.5f : (float)(h->temperature_f - lo) / (hi - lo);
    int y = cold_y - lroundf(f * (cold_y - 170));
    if (plot)
      plot->points[i] = (lv_point_precise_t){x - left, y - 140};
    int temp = fahrenheit ? h->temperature_f
                          : lroundf((h->temperature_f - 32.0f) / 1.8f);
    snprintf(text, sizeof(text), "%d°%c", temp, fahrenheit ? 'F' : 'C');
    const lv_font_t *font = &lv_font_montserrat_24;
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > cell - 4)
      font = &lv_font_montserrat_16;
    t = as_text(card, text, font, AS_MINT, x - cell / 2 + 2, y - 34, cell - 4,
                32);
    centered(t);
    snprintf(text, sizeof(text), "%u%%", h->precipitation_percent);
    t = as_text(card, text, &lv_font_montserrat_20, AS_AMBER, x - cell / 2 + 2,
                baseline + 13, cell - 4, 30);
    centered(t);
    t = as_text(card, h->wind[0] ? h->wind : "CALM", &lv_font_montserrat_14,
                AS_MINT, x - cell / 2 + 2, baseline + 58, cell - 4,
                wind_height);
    centered(t);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  }
  lv_obj_t *foot = as_box(lv_screen_active(), 0, 532, 1000, 44, true);
  as_text(foot,
          "Hourly forecast / temperature / precipitation probability / wind / "
          "local times",
          &lv_font_montserrat_16, AS_MUTED, 14, 12, 970, 26);
}
