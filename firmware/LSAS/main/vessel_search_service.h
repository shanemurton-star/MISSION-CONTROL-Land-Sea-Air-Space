#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "maritime_service.h"

#define VESSEL_SEARCH_MAX_RESULTS 8U

typedef enum { VESSEL_SEARCH_IDLE, VESSEL_SEARCH_LOADING,
               VESSEL_SEARCH_READY, VESSEL_SEARCH_ERROR } vessel_search_status_t;

typedef struct {
    vessel_search_status_t status;
    esp_err_t error;
    uint32_t version;
    size_t count;
    maritime_vessel_t vessels[VESSEL_SEARCH_MAX_RESULTS];
} vessel_search_result_t;

esp_err_t vessel_search_service_init(void);
esp_err_t vessel_search_service_request(const char *url);
bool vessel_search_service_copy_latest(vessel_search_result_t *result);
