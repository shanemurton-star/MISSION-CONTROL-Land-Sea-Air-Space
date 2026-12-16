#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define WEATHER_MAX_HOURLY 12U

typedef enum {
    WEATHER_DISABLED,
    WEATHER_LOADING,
    WEATHER_CURRENT,
    WEATHER_CACHED,
    WEATHER_ERROR,
} weather_status_t;

typedef struct {
    int16_t temperature_f;
    uint8_t precipitation_percent;
    char time[20];
    char condition[48];
    char wind[24];
} weather_hour_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    float temperature_f;
    float humidity_percent;
    float dew_point_f;
    float wind_speed_mph;
    float wind_gust_mph;
    float pressure_in_hg;
    float pm2_5;
    float pm10;
    float uv_index;
    int16_t us_aqi;
    bool air_quality_valid;
    int16_t today_high_f;
    int16_t today_low_f;
    int16_t tomorrow_high_f;
    int16_t tomorrow_low_f;
    bool has_today_high;
    bool has_today_low;
    bool has_tomorrow_high;
    bool has_tomorrow_low;
    char condition[64];
    char today_condition[48];
    char tomorrow_condition[48];
    char wind_direction[8];
    char station_id[12];
    char alert[96];
    char alert_description[512];
    char alert_instruction[384];
    char alert_severity[24];
    char alert_urgency[24];
    char alert_expires[40];
    uint8_t alert_count;
    weather_hour_t hourly[WEATHER_MAX_HOURLY];
    size_t hourly_count;
    /* Cache identity: never display one location under another location name. */
    double latitude, longitude;
    /* v3 appends confidence; older v2 caches migrate with alerts unknown. */
    bool alert_status_valid;
    /* Aligned v4 suffix preserves the complete v3 cache prefix. */
    char condition_icon[128] __attribute__((aligned(8)));
} weather_snapshot_t;

typedef struct {
    weather_status_t status;
    esp_err_t last_error;
    weather_snapshot_t snapshot;
} weather_result_t;

esp_err_t weather_service_init(void);
esp_err_t weather_service_start(double latitude, double longitude);
esp_err_t weather_service_set_location(double latitude, double longitude);
esp_err_t weather_service_lookup_zip(const char *postal_code, char *location_name,
                                     size_t location_name_size, double *latitude,
                                     double *longitude);
bool weather_service_copy_latest(weather_result_t *result);
