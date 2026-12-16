#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define RADIO_MODE_COUNT 8U
#define RADIO_SPOT_MAX 40U
#define SIGNAL_REACH_MAX 512U

enum { RADIO_MODE_FT8 = 1U << 0, RADIO_MODE_FT4 = 1U << 1,
       RADIO_MODE_JS8 = 1U << 2, RADIO_MODE_WSPR = 1U << 3,
       RADIO_MODE_PSK = 1U << 4, RADIO_MODE_RTTY = 1U << 5,
       RADIO_MODE_CW = 1U << 6, RADIO_MODE_OTHER = 1U << 7 };

typedef enum { RADIO_SPOTS_IDLE, RADIO_SPOTS_LOADING, RADIO_SPOTS_CURRENT,
               RADIO_SPOTS_CACHED, RADIO_SPOTS_ERROR,
               RADIO_SPOTS_RATE_LIMITED } radio_spots_status_t;

typedef struct {
    char sender[20];
    char sender_grid[9];
    char receiver[20];
    char mode[12];
    char band[8];
    float frequency_mhz;
    float distance_miles;
    float bearing_degrees;
    int16_t snr;
    int64_t reported_at_utc;
    uint8_t mode_bit;
} radio_spot_t;

typedef struct {
    uint16_t reports;
    float farthest_miles;
    char farthest_call[20];
} radio_band_activity_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    uint16_t total_reports;
    uint16_t mode_counts[RADIO_MODE_COUNT];
    uint16_t band_counts[11];
    uint8_t spot_count;
    radio_spot_t spots[RADIO_SPOT_MAX];
    radio_band_activity_t activity[11][RADIO_MODE_COUNT];
    bool activity_complete;
} radio_spots_snapshot_t;

typedef struct {
    radio_spots_status_t status;
    esp_err_t last_error;
    uint8_t mode_mask;
    radio_spots_snapshot_t snapshot;
} radio_spots_result_t;

typedef struct {
    char receiver[20];
    char receiver_grid[9];
    char mode[12];
    char band[8];
    float latitude;
    float longitude;
    float frequency_mhz;
    float distance_miles;
    float bearing_degrees;
    int16_t snr;
    int64_t reported_at_utc;
    uint8_t band_index;
    uint8_t mode_bit;
} signal_reach_spot_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    uint16_t total_reports;
    uint16_t receiver_count;
    bool receiver_limit_reached;
    char callsign[20];
    signal_reach_spot_t spots[SIGNAL_REACH_MAX];
} signal_reach_snapshot_t;

typedef struct {
    radio_spots_status_t status;
    esp_err_t last_error;
    int64_t next_refresh_utc;
    signal_reach_snapshot_t snapshot;
} signal_reach_result_t;

typedef struct {
 char callsign[20];radio_spots_status_t status;int64_t fetched_at_utc,next_refresh_utc;
 uint16_t receivers,reports,bands[11];float farthest_miles;
 bool limited,distance_valid,has_snapshot;
} reach_summary_t;
bool radio_spots_service_copy_reach_summary(reach_summary_t *out);
bool radio_spots_service_grid_alerts_enabled(void);
esp_err_t radio_spots_service_set_grid_alerts(bool enabled);

esp_err_t radio_spots_service_init(void);
esp_err_t radio_spots_service_start(double latitude, double longitude);
void radio_spots_service_set_location(double latitude, double longitude);
uint8_t radio_spots_service_mode_mask(void);
esp_err_t radio_spots_service_set_mode_mask(uint8_t mask);
bool radio_spots_service_copy_latest(radio_spots_result_t *result);
esp_err_t radio_spots_service_set_station_callsign(const char *callsign);
bool radio_spots_service_get_station_callsign(char *callsign, size_t size);
esp_err_t radio_spots_service_set_station_grid(const char *grid);
bool radio_spots_service_get_station_grid(char *grid, size_t size);
esp_err_t radio_spots_service_start_signal_reach(const char *callsign,
                                                 double latitude,
                                                 double longitude);
bool radio_spots_service_copy_signal_reach(signal_reach_result_t *result);
bool radio_spots_service_peek_signal_reach(radio_spots_status_t *status,
                                           int64_t *fetched_at_utc,
                                           int64_t *next_refresh_utc,
                                           bool *has_snapshot);

#include "feed_timing.h"
/* Background scheduler owns the next remote launch; provider owns in-flight
 * progress. Observational only: these APIs never request or reschedule IO. */
void radio_spots_service_background_deadline(uint64_t deadline_ms);
bool radio_spots_service_timing(feed_timing_t *out);
