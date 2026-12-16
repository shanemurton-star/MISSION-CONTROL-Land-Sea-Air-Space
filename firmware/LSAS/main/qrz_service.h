#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"

typedef enum {
    QRZ_SYNC_DISABLED,
    QRZ_SYNC_IDLE,
    QRZ_SYNC_CONNECTING,
    QRZ_SYNC_FETCHING,
    QRZ_SYNC_IMPORTING,
    QRZ_SYNC_CURRENT,
    QRZ_SYNC_AUTH_REQUIRED,
    QRZ_SYNC_ERROR,
} qrz_sync_status_t;

typedef struct {
    bool configured;
    bool callbook_configured;
    bool api_key_saved;
    uint8_t api_key_length;
    char username[48];
} qrz_service_config_t;

typedef struct {
    qrz_sync_status_t status;
    esp_err_t last_error;
    uint32_t revision;
    uint32_t pages;
    uint32_t fetched;
    uint32_t imported;
    uint32_t duplicates;
    uint32_t rejected;
    uint64_t last_log_id;
    time_t last_sync_utc;
    time_t next_sync_utc;
    char message[96];
    bool api_key_saved; /* RAM snapshot only; no credentials exposed. */
} qrz_sync_state_t;

esp_err_t qrz_service_init(void);
bool qrz_service_get_config(qrz_service_config_t *config);
bool qrz_service_copy_state(qrz_sync_state_t *state);
esp_err_t qrz_service_set_api_key(const char *api_key);
esp_err_t qrz_service_start(void);
esp_err_t qrz_service_request_sync(void);
esp_err_t qrz_service_request_full_sync(void);
