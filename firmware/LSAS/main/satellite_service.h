#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define SATELLITE_COUNT 8U

typedef enum { SATELLITE_IDLE, SATELLITE_LOADING, SATELLITE_CURRENT,
               SATELLITE_CACHED, SATELLITE_ERROR } satellite_status_t;

typedef struct {
    char name[25];
    uint32_t catalog_number;
    uint32_t aos_utc;
    uint32_t max_utc;
    uint32_t los_utc;
    float max_elevation;
    float aos_azimuth;
    float los_azimuth;
    float azimuth;
    float elevation;
    float range_km;
    bool above_horizon;
    bool valid;
} satellite_record_t;

typedef struct {
    uint32_t schema_version;
    int64_t calculated_at_utc;
    uint8_t valid_count;
    satellite_record_t satellites[SATELLITE_COUNT];
} satellite_snapshot_t;

typedef struct {
    satellite_status_t status;
    esp_err_t last_error;
    satellite_snapshot_t snapshot;
} satellite_result_t;

#ifdef __cplusplus
extern "C" {
#endif
esp_err_t satellite_service_init(void);
esp_err_t satellite_service_start(double latitude, double longitude);
void satellite_service_set_location(double latitude, double longitude);
bool satellite_service_copy_latest(satellite_result_t *result);
/* Oldest retrieval time among loaded TLEs, not orbital epoch. */
uint32_t satellite_service_tle_fetched_at(void);
#ifdef __cplusplus
}
#endif
