#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "aprs_types.h"

typedef struct aprs_store aprs_store_t;

aprs_store_t *aprs_store_create(double home_latitude, double home_longitude,
                                uint16_t expiration_minutes);
void aprs_store_destroy(aprs_store_t *store);
void aprs_store_set_home(aprs_store_t *store, double latitude, double longitude);
void aprs_store_set_expiration(aprs_store_t *store, uint16_t expiration_minutes);
void aprs_store_set_favorites(aprs_store_t *store, const char favorites[APRS_FAVORITES_MAX][APRS_CALLSIGN_LENGTH]);
void aprs_store_apply(aprs_store_t *store, const aprs_observation_t *observation);
void aprs_store_expire(aprs_store_t *store, int64_t now_utc);
bool aprs_store_copy_track(aprs_store_t *store, const char *identity, aprs_track_t *track);
void aprs_store_snapshot(aprs_store_t *store, uint32_t packets_received,
                         uint32_t revision, int64_t now_utc, aprs_snapshot_t *snapshot);
