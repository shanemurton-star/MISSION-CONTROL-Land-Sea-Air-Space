#pragma once
#include "lvgl.h"

enum { HAM_SOLAR, HAM_BANDS, HAM_POTA, HAM_LOGBOOK, HAM_REACH, HAM_SPOTTING, HAM_CONTACT, HAM_APRS, HAM_TILE_COUNT };
enum { HAM_MY_POTA = HAM_SPOTTING }; /* Source compatibility; tile now Spotting. */
extern const lv_font_t ham_title_font, ham_header_font, ham_clock_font;
enum { MISSION_WEATHER, MISSION_MARITIME, MISSION_AIRCRAFT, MISSION_SATELLITES, MISSION_HAM, MISSION_TILE_COUNT };
bool mission_overview_active(void);
void mission_overview_create(const lv_event_cb_t actions[MISSION_TILE_COUNT],const char *call,const char *grid,
                             lv_event_cb_t menu_action,lv_event_cb_t settings_action);
/* All handles belong to the current screen; reset before screen teardown. */
void ham_overview_reset(void);
bool ham_overview_active(void);
void ham_overview_create(const lv_event_cb_t actions[HAM_TILE_COUNT], const char *call, const char *grid,
                         lv_event_cb_t menu_action, lv_event_cb_t settings_action);
void ham_overview_clock(const char *local, const char *local_date, const char *utc, const char *utc_date);
void ham_overview_row(unsigned tile, unsigned row, const char *caption, const char *value, uint32_t color);
void ham_overview_status(unsigned tile, const char *status);

void ham_overview_alert_action(lv_event_cb_t action);
void ham_overview_alerts(unsigned count,bool available);
void ham_overview_clear(unsigned tile);
void ham_overview_contact_country(const char *country);
