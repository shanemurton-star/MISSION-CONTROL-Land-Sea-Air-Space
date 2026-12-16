#pragma once
#include "lvgl.h"
void rf_editorial_create(const lv_event_cb_t actions[8], const char *call,
                         const char *grid, lv_event_cb_t menu,
                         lv_event_cb_t settings);
void rf_editorial_reset(void);
bool rf_editorial_active(void);
void rf_editorial_clock(const char *local, const char *date, const char *utc);
void rf_editorial_row(unsigned tile, unsigned row, const char *value,
                      uint32_t semantic);
void rf_editorial_status(unsigned tile, const char *status);
void rf_editorial_clear(unsigned tile);
void rf_editorial_contact_country(const char *country);
void rf_editorial_alert_action(lv_event_cb_t action);
void rf_editorial_alerts(unsigned count, bool available);
