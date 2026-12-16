#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "sports_data.h"

typedef enum {
    FEED_SERVICE_DISABLED,
    FEED_SERVICE_LOADING,
    FEED_SERVICE_CURRENT,
    FEED_SERVICE_CACHED,
    FEED_SERVICE_ERROR,
} feed_service_status_t;

typedef struct {
    feed_service_status_t status;
    esp_err_t last_error;
    sports_snapshot_t snapshot;
} feed_service_result_t;

esp_err_t feed_service_init(void);
esp_err_t feed_service_set_favorites(const uint32_t team_masks[6]);
esp_err_t feed_service_start(const char *url);
bool feed_service_copy_latest(feed_service_result_t *result);
esp_err_t feed_service_parse_json(const char *json, size_t length,
                                  sports_snapshot_t *snapshot);
