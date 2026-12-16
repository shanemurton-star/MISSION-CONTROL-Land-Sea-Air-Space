#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define VESSEL_DETAIL_MAX_TRACK 48U

typedef enum { VESSEL_DETAIL_IDLE, VESSEL_DETAIL_LOADING,
               VESSEL_DETAIL_READY, VESSEL_DETAIL_ERROR } vessel_detail_status_t;

typedef struct {
    int64_t observed_at_utc;
    float latitude;
    float longitude;
} vessel_track_point_t;

typedef struct {
    char name[32];
    char status[12];
    float distance_nm;
    int16_t eta_minutes;
} vessel_passage_point_t;

typedef struct {
    int64_t observed_at_utc;
    char checkpoint[32];
    char direction[12];
} vessel_passage_event_t;

typedef struct {
    vessel_detail_status_t status;
    esp_err_t error;
    uint32_t mmsi;
    uint32_t version;
    size_t track_count;
    vessel_track_point_t track[VESSEL_DETAIL_MAX_TRACK];
    size_t passage_count;
    vessel_passage_point_t passage[4];
    size_t recent_passage_count;
    vessel_passage_event_t recent_passages[3];
    bool camera_available;
    char camera_name[40];
} vessel_detail_result_t;

esp_err_t vessel_detail_service_init(void);
esp_err_t vessel_detail_service_request(const char *url, uint32_t mmsi);
esp_err_t vessel_detail_service_request_local(uint32_t mmsi);
void vessel_detail_service_record_position(uint32_t mmsi, double latitude,
                                           double longitude, int64_t observed_at_utc);
bool vessel_detail_service_copy_latest(vessel_detail_result_t *result);
