#include "ham_overview.h"
#include "mission_editorial.h"
#include "rf_editorial.h"
/* Thin compatibility facade: each screen owns and resets its native handles. */
void ham_overview_reset(void) {
  mission_editorial_reset();
  rf_editorial_reset();
}
bool ham_overview_active(void) { return rf_editorial_active(); }
bool mission_overview_active(void) { return mission_editorial_active(); }
void ham_overview_create(const lv_event_cb_t actions[HAM_TILE_COUNT],
                         const char *call, const char *grid, lv_event_cb_t menu,
                         lv_event_cb_t settings) {
  ham_overview_reset();
  rf_editorial_create(actions, call, grid, menu, settings);
}
void mission_overview_create(const lv_event_cb_t actions[MISSION_TILE_COUNT],
                             const char *call, const char *grid,
                             lv_event_cb_t menu, lv_event_cb_t settings) {
  (void)settings;
  ham_overview_reset();
  mission_editorial_create(actions, call, grid, menu);
}
void ham_overview_clock(const char *local, const char *ld, const char *utc,
                        const char *ud) {
  (void)ud;
  if (mission_editorial_active())
    mission_editorial_clock(local, ld, utc);
  else
    rf_editorial_clock(local, ld, utc);
}
void ham_overview_row(unsigned tile, unsigned row, const char *caption,
                      const char *value, uint32_t color) {
  (void)caption;
  if (mission_editorial_active())
    mission_editorial_row(tile, row, value, color);
  else
    rf_editorial_row(tile, row, value, color);
}
void ham_overview_status(unsigned tile, const char *status) {
  if (mission_editorial_active())
    mission_editorial_status(tile, status);
  else
    rf_editorial_status(tile, status);
}
void ham_overview_alert_action(lv_event_cb_t action) {
  rf_editorial_alert_action(action);
}
void ham_overview_alerts(unsigned count, bool available) {
  rf_editorial_alerts(count, available);
}
void ham_overview_clear(unsigned tile) { rf_editorial_clear(tile); }
void ham_overview_contact_country(const char *country) {
  rf_editorial_contact_country(country);
}
