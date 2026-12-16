#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

typedef enum {
    OTA_SERVICE_IDLE,
    OTA_SERVICE_DOWNLOADING,
    OTA_SERVICE_READY_TO_REBOOT,
    OTA_SERVICE_FAILED,
} ota_service_status_t;

typedef void (*ota_service_callback_t)(ota_service_status_t status,
                                       size_t bytes_read,
                                       esp_err_t error);

esp_err_t ota_service_confirm_running_image(void);
esp_err_t ota_service_start(const char *https_url, ota_service_callback_t callback);
bool ota_service_is_busy(void);
