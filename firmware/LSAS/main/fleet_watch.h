#pragma once
#include "aircraft_history.h"
#include "ui_theme.h"
enum {
  FLEET_SEARCH = 1,
  FLEET_LOCATE,
  FLEET_EDIT,
  FLEET_SAVE,
  FLEET_REMOVE,
  FLEET_PROFILE,
  FLEET_TRACK,
  FLEET_NEWER,
  FLEET_OLDER,
  FLEET_HISTORY_MODE,
  FLEET_HISTORY_RECENT,
  FLEET_SELECT_BASE = 100
};
typedef struct {
  lv_obj_t *root, *query, *friendly, *keyboard, *identity, *registration,
      *state, *position, *observed, *attributes, *archive, *history,
      *rows[AH_PAGE_SIZE], *row_positions[AH_PAGE_SIZE],
      *row_locations[AH_PAGE_SIZE], *row_altitudes[AH_PAGE_SIZE], *row_speeds[AH_PAGE_SIZE], *favorites[8],
      *checks[8],*save, *history_title, *history_mode, *background, *recent_mode, *year_mode, *saved_list, *storage;
  lv_obj_t *controls[16];
  void (*action)(unsigned);
} fleet_watch_t;
void fleet_watch_create(fleet_watch_t *v, const aircraft_favorite_t *favorites,
                        size_t n, lv_event_cb_t menu, lv_event_cb_t close,
                        void (*action)(unsigned));
void fleet_watch_select(fleet_watch_t *v, unsigned selected,
                        const aircraft_target_t *target, const char *name);
void fleet_watch_history(fleet_watch_t *v, const aircraft_history_result_t *r,
                         const aircraft_history_status_t *s);
void fleet_watch_position(fleet_watch_t *v, const aircraft_target_t *t,
                          int64_t received, bool current);

void fleet_watch_history_mode(fleet_watch_t *view, bool year_archive);
