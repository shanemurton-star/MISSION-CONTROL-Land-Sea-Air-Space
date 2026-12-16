#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define MARITIME_MAX_VESSELS 40U
#define MARITIME_MAX_PASSAGES 8U
#define MARITIME_MAX_FLEET 12U

typedef enum { MARITIME_DISABLED, MARITIME_LOADING, MARITIME_CURRENT,
               MARITIME_CACHED, MARITIME_ERROR } maritime_status_t;

typedef struct {
    uint32_t mmsi;
    char name[40];
    char call_sign[16];
    char destination[40];
    char region[16];
    char movement[16];
    char next_checkpoint[40];
    double latitude;
    double longitude;
    float speed_knots;
    float course;
    uint16_t heading;
    uint8_t ship_type;
    uint16_t length_m;
    uint16_t beam_m;
    float draft_m;
    int64_t updated_at_utc;
    int64_t position_received_at_utc;
    uint32_t imo;
    uint8_t navigation_status;
    int16_t checkpoint_eta_minutes;
} maritime_vessel_t;

typedef struct {
    bool valid;
    bool conditions_valid;
    int64_t level_observed_at_utc;
    float level_m_igld85;
    float temperature_c;
    float wind_knots;
    float wind_direction_deg;
    char station_name[32];
    char observed_utc[24];
    char conditions[40];
    char conditions_station[16];
} maritime_waterway_t;

typedef struct {
    uint32_t mmsi;
    int64_t observed_at_utc;
    char name[40];
    char checkpoint[40];
    char direction[12];
} maritime_passage_t;

typedef struct {
    uint32_t mmsi;
    bool live;
    int64_t updated_at_utc;
    char name[40];
    char region[16];
    char last_checkpoint[40];
    double latitude;
    double longitude;
    float speed_knots;
    float course;
} maritime_fleet_vessel_t;

typedef struct {
    uint64_t messages;
    uint32_t active_vessels;
    uint32_t stored_vessels;
    uint32_t stored_sightings;
    uint32_t stored_passages;
    uint32_t database_bytes;
    int64_t last_message_utc;
} maritime_gateway_metrics_t;

typedef struct {
    uint32_t schema_version;
    int64_t generated_at_utc;
    bool provider_connected;
    bool ais_key_required;
    char region[48];
    maritime_vessel_t vessels[MARITIME_MAX_VESSELS];
    size_t vessel_count;
    maritime_waterway_t waterways[5]; /* First three retain legacy station ordering. */
    maritime_passage_t passages[MARITIME_MAX_PASSAGES];
    size_t passage_count;
    uint16_t passage_count_24h;
    maritime_fleet_vessel_t fleet[MARITIME_MAX_FLEET];
    size_t fleet_count;
    maritime_gateway_metrics_t gateway;
} maritime_snapshot_t;

typedef struct {
    maritime_status_t status;
    esp_err_t last_error;
    maritime_snapshot_t snapshot;
} maritime_result_t;

esp_err_t maritime_service_init(void);
esp_err_t maritime_service_start(const char *url);
bool maritime_service_has_api_key(void);
uint32_t maritime_service_api_key_fingerprint(void);
esp_err_t maritime_service_set_api_key(const char *api_key);
bool maritime_service_is_direct(void);
esp_err_t maritime_service_set_region(const char *region);
esp_err_t maritime_service_set_favorites(const char *region, const uint32_t *mmsi, size_t count);
bool maritime_service_copy_latest(maritime_result_t *result);
