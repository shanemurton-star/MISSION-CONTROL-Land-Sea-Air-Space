#pragma once
#include "ui_theme.h"
typedef enum {
  NAV_HOME,
  NAV_WEATHER,
  NAV_MARITIME,
  NAV_AIRCRAFT,
  NAV_SATELLITES,
  NAV_RF,
  NAV_HEALTH,
  NAV_SOLAR,
  NAV_BANDS,
  NAV_PARKS,
  NAV_LOGBOOK,
  NAV_REACH,
  NAV_MY_POTA,
  NAV_CONTACT,
  NAV_APRS,
  NAV_GRID,
  NAV_SETTINGS,
  NAV_SLEEP,
  NAV_FLEET,
  NAV_SPOTTING
} nav_id_t;
/* A single owned drawer; duplicate opens return NULL. Uses the caller's stable
 * current-page/parent ID. Dismissal deletes the drawer before invoking a route
 * callback. The 1024x600 layout exposes all routes/actions without scrolling;
 * smaller displays use an explicit grouped scrolling fallback. */
lv_obj_t *ui_navigation_create(nav_id_t current, void (*open)(nav_id_t));
