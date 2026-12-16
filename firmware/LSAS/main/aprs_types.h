#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APRS_CALLSIGN_LENGTH 20U
#define APRS_PATH_LENGTH 96U
#define APRS_COMMENT_LENGTH 128U
#define APRS_RAW_LENGTH 256U
#define APRS_SERVER_LENGTH 64U
#define APRS_STATION_CAPACITY 160U
#define APRS_SNAPSHOT_MAX 64U
#define APRS_TRACK_MAX 32U
#define APRS_FAVORITES_MAX 16U

typedef struct {
    double latitude, longitude;
    int64_t heard_at_utc;
} aprs_track_point_t;

typedef struct {
    uint8_t count;
    aprs_track_point_t points[APRS_TRACK_MAX];
} aprs_track_t;

typedef enum {
    APRS_SOURCE_NONE = 0,
    APRS_SOURCE_IS = 1U << 0,
    APRS_SOURCE_RF_DIRECT = 1U << 1,
    APRS_SOURCE_BOTH = APRS_SOURCE_IS | APRS_SOURCE_RF_DIRECT,
} aprs_source_t;

typedef enum {
    APRS_STATION_UNKNOWN,
    APRS_STATION_MOBILE,
    APRS_STATION_FIXED,
    APRS_STATION_WEATHER,
    APRS_STATION_DIGIPEATER,
    APRS_STATION_IGATE,
    APRS_STATION_OBJECT,
} aprs_station_type_t;

typedef enum {
    APRS_IDLE,
    APRS_CONNECTING,
    APRS_CURRENT,
    APRS_CACHED,
    APRS_ERROR,
    APRS_CONFIG_REQUIRED,
} aprs_status_t;

typedef struct {
    char identity[APRS_CALLSIGN_LENGTH];
    char callsign[APRS_CALLSIGN_LENGTH];
    char destination[APRS_CALLSIGN_LENGTH];
    char path[APRS_PATH_LENGTH];
    char comment[APRS_COMMENT_LENGTH];
    char raw[APRS_RAW_LENGTH];
    double latitude;
    double longitude;
    float speed_mph;
    float course_degrees;
    float altitude_feet;
    float temperature_f;
    uint8_t humidity_percent;
    int64_t heard_at_utc;
    int64_t position_at_utc; /* Only a real decoded position refreshes this. */
    uint32_t packet_count;
    uint8_t symbol_table;
    uint8_t symbol_code;
    aprs_station_type_t type;
    uint8_t source_mask;
    bool has_position;
    bool has_speed;
    bool has_course;
    bool has_altitude;
    bool has_weather;
    bool is_object;
} aprs_observation_t;

typedef struct {
    aprs_observation_t observation;
    float distance_miles;
    float bearing_degrees;
} aprs_station_t;

typedef struct {
    uint32_t schema_version;
    uint32_t revision;
    int64_t fetched_at_utc;
    uint32_t packets_received;
    uint16_t tracked_total;
    uint16_t mobile_count;
    uint16_t fixed_count;
    uint16_t weather_count;
    uint16_t infrastructure_count;
    uint8_t station_count;
    aprs_station_t stations[APRS_SNAPSHOT_MAX];
} aprs_snapshot_t;

typedef struct {
    aprs_status_t status;
    int last_error;
    bool connected;
    int64_t next_retry_utc;
    int64_t last_packet_at_utc; /* RAM-only decoded packet time, not snapshot build time. */
    char server_message[96];
    aprs_snapshot_t snapshot;
} aprs_result_t;

typedef struct {
    bool enabled;
    char server[APRS_SERVER_LENGTH];
    uint16_t port;
    uint16_t radius_km;
    uint16_t expiration_minutes;
} aprs_config_t;
