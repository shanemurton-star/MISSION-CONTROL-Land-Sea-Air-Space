#pragma once
#include "lvgl.h"
typedef enum {
  UI_ICON_HOME,
  UI_ICON_WEATHER,
  UI_ICON_SHIP,
  UI_ICON_AIRCRAFT,
  UI_ICON_SATELLITE,
  UI_ICON_RADIO,
  UI_ICON_HEALTH,
  UI_ICON_SUN,
  UI_ICON_BANDS,
  UI_ICON_PARK,
  UI_ICON_BOOK,
  UI_ICON_REACH,
  UI_ICON_MOUNTAIN,
  UI_ICON_SEARCH,
  UI_ICON_APRS,
  UI_ICON_GRID,
  UI_ICON_SETTINGS,
  UI_ICON_SCREEN,
  UI_ICON_WIFI,
  UI_ICON_LOCATION,
  UI_ICON_BELL,
  UI_ICON_HISTORY,
  UI_ICON_STORAGE,
  UI_ICON_DEVICE,
  UI_ICON_CLOSE,
  UI_ICON_MENU,
  UI_ICON_EDIT
} ui_icon_kind_t;
lv_obj_t *ui_icon(lv_obj_t *parent, ui_icon_kind_t kind, int x, int y, int size,
                  uint32_t color);
/* Canonical installed header symbols and 58x52 invisible touch surface. */
lv_obj_t *ui_header_symbol(lv_obj_t *parent, bool wifi, lv_event_cb_t action);
