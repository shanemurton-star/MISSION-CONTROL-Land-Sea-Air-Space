#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum { SOLAR_IDLE, SOLAR_LOADING, SOLAR_CURRENT, SOLAR_CACHED, SOLAR_ERROR } solar_status_t;

typedef struct {int64_t observed_utc;uint32_t interval_seconds;uint8_t quality;} solar_metric_stamp_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    float solar_flux;
    float kp_index;
    int a_index;
    float solar_wind_speed;
    float magnetic_field;
    char xray_class[12];
    char flare_peak_class[12];
    uint8_t radio_blackout;
    uint8_t radiation_storm;
    uint8_t geomagnetic_storm;
    solar_metric_stamp_t observations[9];
    uint16_t valid_metrics;
} solar_snapshot_t;

typedef struct {
    solar_status_t status;
    esp_err_t last_error;
    solar_snapshot_t snapshot;
} solar_result_t;

esp_err_t solar_service_init(void);
esp_err_t solar_service_start(void);
bool solar_service_copy_latest(solar_result_t *result);
