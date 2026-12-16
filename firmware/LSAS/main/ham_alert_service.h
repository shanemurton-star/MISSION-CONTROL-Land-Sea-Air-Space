#pragma once
#include "esp_err.h"
#include "ham_alerts.h"
typedef struct {
  ham_alert_state_t state;
  bool saving;
  esp_err_t save_error;
  uint32_t dropped_aprs, dropped_spots;
  bool history_available, history_pending, preferences_saved, inbox_available;
} ham_alert_result_t;
esp_err_t ham_alert_service_start(void);
bool ham_alert_service_copy(ham_alert_result_t *out);
esp_err_t ham_alert_service_configure(const ham_alert_config_t *config);
void ham_alert_service_mark(uint32_t id, bool dismiss); /* id=0 dismisses all */
/* Raw position observation only. Never call with a carried-forward position. */
void ham_alert_service_aprs(const aprs_observation_t *observation,
                            double home_lat, double home_lon);
bool ham_alert_service_track(const char *identity, aprs_track_t *out);

/* Home/favorite changes establish a new fence baseline, never a crossing. */
void ham_alert_service_reset_aprs(void);

bool ham_alert_service_get_config(ham_alert_config_t *config);
bool ham_alert_service_summary(unsigned *unread);

/* Calls never touch LVGL and never block the ingest worker on the inbox lock. */
bool ham_alert_service_legacy_ready(ham_alert_config_t *);
void ham_alert_service_external_watches(bool ready);
bool ham_alert_service_spot(uint32_t id,const char *call,const char *context,
 const char *band,const char *mode,int64_t event,bool sound);
bool ham_alert_service_notification(uint32_t *revision,ham_alert_t *event,bool *muted);
void ham_alert_service_pota_event(const char *call,const char *park,const char *band,
 const char *mode,int64_t event);
