#pragma once
#include "lvgl.h"
#include "weather_service.h"
void mission_editorial_create(const lv_event_cb_t actions[5], const char *call,
                              const char *grid, lv_event_cb_t menu);
void mission_editorial_reset(void);
bool mission_editorial_active(void);
void mission_editorial_clock(const char *local, const char *date,
                             const char *utc);
void mission_editorial_row(unsigned tile, unsigned row, const char *value,
                           uint32_t color);
void mission_editorial_status(unsigned tile, const char *status);
void mission_editorial_clear(unsigned tile, const char *status);
void mission_editorial_weather(const weather_snapshot_t *snapshot,
                               bool fahrenheit, weather_status_t status);
