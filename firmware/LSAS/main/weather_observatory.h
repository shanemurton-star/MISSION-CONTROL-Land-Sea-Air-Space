#pragma once
#include "lvgl.h"
#include "weather_locked_style.h"
#include "weather_service.h"
#include <time.h>
typedef struct {
 lv_obj_t *forecast_rows[2], *bottom_row;
  lv_obj_t *source, *lamp, *astronomy[3], *temperature, *condition, *wind,
      *direction, *gust;
  lv_obj_t *humidity, *aqi, *category, *environment[3], *high_low[2],
      *forecast[2], *icons[3];
  lv_obj_t *alerts, *forecast_card, *local, *date, *utc;
  lv_obj_t *root, *menu, *wifi, *location, *degree, *unit, *wind_unit,
      *aqi_icon, *alert_icon, *alert_control, *period_control[2];
} weather_observatory_t;
void weather_observatory_create(weather_observatory_t *v, const char *location,
                                bool fahrenheit, lv_event_cb_t menu,
                                lv_event_cb_t settings, lv_event_cb_t forecast,
                                lv_event_cb_t alert);
void weather_observatory_source(weather_observatory_t *v, const char *text,
                                uint32_t color);
/* Caller retains source-state/snapshot eligibility and fetched-at gates. */
void forecast_observatory_create(const weather_snapshot_t *w, bool fahrenheit,
                                 const char *location, const char *source,
                                 lv_event_cb_t menu, lv_event_cb_t settings,
                                 lv_event_cb_t close);

void weather_observatory_data(weather_observatory_t *,
                              const weather_snapshot_t *, bool,
                              weather_status_t);
void weather_observatory_alerts(weather_observatory_t *,
                                const weather_snapshot_t *, weather_status_t);
void weather_observatory_time(weather_observatory_t *, const struct tm *,
                              const struct tm *, const char *, const char *,
                              const char *);
