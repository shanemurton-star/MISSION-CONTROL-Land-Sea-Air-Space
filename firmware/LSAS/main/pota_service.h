#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define POTA_MAX_SPOTS 32U
#define POTA_MAP_MAX_TILES 12U
#define POTA_MAP_TILE_SIZE 256U
#define POTA_MAP_VIEW_WIDTH 596U
#define POTA_MAP_VIEW_HEIGHT 368U
#define POTA_MAP_ZOOM 6U
#define POTA_MAP_MIN_ZOOM 3U
#define POTA_MAP_MAX_ZOOM 10U

typedef enum { POTA_IDLE, POTA_LOADING, POTA_CURRENT, POTA_CACHED, POTA_ERROR } pota_status_t;

typedef struct {
    char activator[20];
    char reference[20];
    char park_name[64];
    char location[32];
    char frequency[16];
    char mode[12];
    float latitude;
    float longitude;
    float distance_miles;
    float bearing_degrees;
} pota_spot_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    uint16_t total_active;
    uint8_t spot_count;
    pota_spot_t spots[POTA_MAX_SPOTS];
} pota_snapshot_t;

typedef struct {
    pota_status_t status;
    esp_err_t last_error;
    uint32_t snapshot_revision; /* RAM-only publication identity, not saved to SD. */
    pota_snapshot_t snapshot;
} pota_result_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    char callsign[20];
    char name[64];
    char qth[64];
    uint32_t hunter_parks;
    uint32_t hunter_qsos;
    uint32_t activator_parks;
    uint32_t activator_activations;
    uint32_t activator_qsos;
    uint32_t attempted_parks;
    uint32_t attempted_activations;
    uint32_t attempted_qsos;
    uint32_t awards;
    uint32_t endorsements;
} pota_profile_snapshot_t;

typedef struct {
    pota_status_t status;
    esp_err_t last_error;
    pota_profile_snapshot_t snapshot;
} pota_profile_result_t;

typedef struct {
    const uint8_t *data;
    size_t size;
    int16_t x;
    int16_t y;
} pota_map_tile_t;

typedef struct {
    uint32_t generation;
    bool loading;
    bool ready;
    uint8_t tile_count;
    uint8_t zoom;
    float miles_per_pixel;
    /* Projection geometry belongs to this tile generation, not mutable globals. */
    double left_world_pixel;
    double top_world_pixel;
    double center_world_x;
    double center_latitude;
    double center_longitude;
    char status[64];
    bool rgb565; /* Immutable styled worker frame; raw service tiles remain PNG. */
    pota_map_tile_t tiles[POTA_MAP_MAX_TILES];
} pota_map_result_t;

esp_err_t pota_service_init(void);
esp_err_t pota_service_start(double latitude, double longitude);
void pota_service_set_location(double latitude, double longitude);
bool pota_service_copy_latest(pota_result_t *result);
bool pota_service_peek(pota_status_t *status, int64_t *fetched_at_utc,
                       uint32_t *snapshot_revision);
esp_err_t pota_service_start_profile(const char *callsign);
bool pota_service_copy_profile(pota_profile_result_t *result);
esp_err_t pota_service_request_map(double latitude, double longitude);
esp_err_t pota_service_request_map_zoom(double latitude, double longitude, uint8_t zoom);
bool pota_map_matches(const pota_map_result_t *map, double latitude, double longitude, uint8_t zoom);
uint8_t pota_map_zoom_for_radius(double latitude, double radius_km);
bool pota_service_copy_map(pota_map_result_t *result);
/* copy_map is metadata only: its tile pointers are borrowed. Rendering must
 * acquire a ready generation and keep the lease until all images/caches stop
 * using its bytes. Acquire is nonblocking; release is safe from either task. */
typedef struct map_tile_owner pota_map_lease_t;
bool pota_service_acquire_map(pota_map_result_t *result, pota_map_lease_t **lease);
void pota_service_release_map(pota_map_lease_t *lease);
/* Retain an already-owned immutable frame (e.g. for a trail overlay). */
void pota_service_retain_map(pota_map_lease_t *lease);
bool pota_service_project_to_map(double latitude, double longitude, int16_t *x, int16_t *y);
bool pota_map_project(const pota_map_result_t *map, double latitude, double longitude,
                       int16_t *x, int16_t *y);

#include "feed_timing.h"
/* Background scheduler owns the next remote launch; provider owns in-flight
 * progress. Observational only: these APIs never request or reschedule IO. */
void pota_service_background_deadline(uint64_t deadline_ms);
bool pota_service_timing(feed_timing_t *out);
