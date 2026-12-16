#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum { CAMERA_IDLE, CAMERA_LOADING, CAMERA_READY, CAMERA_ERROR } camera_status_t;

typedef struct {
    camera_status_t status;
    esp_err_t error;
    const uint8_t *data;
    size_t data_size;
    uint32_t version;
} camera_result_t;

esp_err_t camera_service_init(void);
esp_err_t camera_service_request(const char *url);
bool camera_service_copy_latest(camera_result_t *result);
