#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "aprs_types.h"
#include "aprs_overview.h"

esp_err_t aprs_service_init(void);
esp_err_t aprs_service_start(const char *callsign, double latitude, double longitude);
void aprs_service_set_location(double latitude, double longitude);
bool aprs_service_copy_latest(aprs_result_t *result);
/* Small nonblocking summary; avoids copying the complete station snapshot. */
bool aprs_service_copy_overview(aprs_overview_t *out);
bool aprs_service_peek(aprs_status_t *status, bool *connected, uint32_t *revision);
bool aprs_service_get_config(aprs_config_t *config);
esp_err_t aprs_service_set_config(const aprs_config_t *config);
bool aprs_service_is_favorite(const char *identity);
bool aprs_service_favorite_save_state(bool *saving, esp_err_t *error);
esp_err_t aprs_service_toggle_favorite(const char *identity);
bool aprs_service_copy_track(const char *identity, aprs_track_t *track);

/* Nonblocking health metadata; no station-array copy or network work. */
typedef struct {aprs_status_t status;bool enabled,connected;int64_t last_snapshot,next_retry;esp_err_t error;char message[96];} aprs_health_t;
bool aprs_service_health(aprs_health_t *);
