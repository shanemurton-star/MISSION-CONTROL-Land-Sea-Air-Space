#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define AIRCRAFT_MAX_TARGETS 24
#define AIRCRAFT_TRACK_POINTS 24
#define AIRCRAFT_FAVORITES_MAX 8

typedef enum {
    AIRCRAFT_IDLE,
    AIRCRAFT_LOADING,
    AIRCRAFT_CURRENT,
    AIRCRAFT_CACHED,
    AIRCRAFT_ERROR,
} aircraft_status_t;

typedef struct {
    char hex[9];
    char callsign[12];
    char registration[16];
    char type[12];
    char category[4];
    char description[44];
    char operator_name[44];
    char emergency[12];
    char squawk[8];
    double latitude;
    double longitude;
    float distance_nm;
    float bearing_degrees;
    float altitude_feet;
    float ground_speed_knots;
    float track_degrees;
    float seen_seconds;
    int32_t vertical_rate_fpm;
    uint32_t database_flags;
    bool on_ground;
    bool position_valid, altitude_valid, speed_valid, position_age_valid, course_valid, vertical_rate_valid;
} aircraft_target_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    double center_latitude;
    double center_longitude;
    uint16_t reported_count;
    uint8_t target_count;
    char provider[16];
    aircraft_target_t targets[AIRCRAFT_MAX_TARGETS];
} aircraft_snapshot_t;

typedef struct {
    aircraft_status_t status;
    esp_err_t last_error;
    uint32_t snapshot_revision; /* RAM-only; not part of the persisted snapshot. */
    aircraft_snapshot_t snapshot;
} aircraft_result_t;

typedef struct {
    double latitude;
    double longitude;
    float altitude_feet;
    float speed_knots;
    int64_t timestamp_utc;
} aircraft_track_point_t;

typedef enum {
    AIRCRAFT_ROUTE_IDLE,
    AIRCRAFT_ROUTE_LOADING,
    AIRCRAFT_ROUTE_CURRENT,
    AIRCRAFT_ROUTE_ERROR,
} aircraft_route_status_t;

typedef struct {
    aircraft_route_status_t status;
    char callsign[12];
    char airline[48];
    char origin_code[8];
    char origin_city[40];
    char destination_code[8];
    char destination_city[40];
    char message[40];
} aircraft_route_result_t;

typedef struct {
    char hex[9];
    char registration[16];
    char type[12];
    char operator_name[44];
    char friendly_name[28];
} aircraft_favorite_t;

typedef enum {
    AIRCRAFT_LOOKUP_IDLE,
    AIRCRAFT_LOOKUP_LOADING,
    AIRCRAFT_LOOKUP_CURRENT,
    AIRCRAFT_LOOKUP_NOT_FOUND,
    AIRCRAFT_LOOKUP_ERROR,
} aircraft_lookup_status_t;

typedef struct {
    aircraft_lookup_status_t status;
    char query[20];
    aircraft_target_t target;
    bool live_position;
    int64_t fetched_at_utc;
    char message[64];
} aircraft_lookup_result_t;

esp_err_t aircraft_service_init(void);
esp_err_t aircraft_service_start(double latitude, double longitude);
bool aircraft_service_copy_latest(aircraft_result_t *result);
bool aircraft_service_peek(aircraft_status_t *status, int64_t *fetched_at_utc,
                           uint32_t *snapshot_revision);
size_t aircraft_service_copy_track(const char *hex, aircraft_track_point_t *points,
                                   size_t capacity);
bool aircraft_service_is_favorite(const char *hex);
esp_err_t aircraft_service_set_favorite(const char *hex, bool favorite);
size_t aircraft_service_copy_favorites(char favorites[][9], size_t capacity);
esp_err_t aircraft_service_set_favorite_target(const aircraft_target_t *target, bool favorite);
esp_err_t aircraft_service_set_favorite_label(const char *hex, const char *friendly_name);
size_t aircraft_service_copy_favorite_records(aircraft_favorite_t *favorites, size_t capacity);
esp_err_t aircraft_service_request_route(const char *callsign);
bool aircraft_service_copy_route(aircraft_route_result_t *result);
esp_err_t aircraft_service_request_lookup(const char *registration_or_hex);
bool aircraft_service_copy_lookup(aircraft_lookup_result_t *result);

typedef struct {int64_t last_check_utc,next_check_utc;uint32_t checks,positions;char last_hex[9],message[64];} aircraft_fleet_watch_status_t;
bool aircraft_service_fleet_watch_status(aircraft_fleet_watch_status_t *status);
