#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define WSJTX_MULTICAST_ADDRESS "239.255.0.0"
#define WSJTX_MULTICAST_PORT 2237U

typedef enum {
    WSJTX_IDLE,
    WSJTX_LISTENING,
    WSJTX_LIVE,
    WSJTX_ERROR,
} wsjtx_status_t;

typedef struct {
    wsjtx_status_t status;
    esp_err_t last_error;
    uint32_t revision;
    uint32_t last_packet_ms;
    uint64_t dial_frequency_hz;
    char client_id[32];
    char callsign[20];
    char grid[9];
    char mode[16];
    char station_callsign[20];
    char station_grid[9];
    char radio_state[24];
    bool transmitting,decoding;
    char callbook_provider[12];
    char callbook_name[64];
    char callbook_location[64];
    char callbook_country[48];
    char callbook_state[16];
    char callbook_grid[9];
    char callbook_image_url[256];
    char lookup_status[64];
    bool callbook_valid;
    float distance_miles;
    float bearing_degrees;
} wsjtx_result_t;

typedef struct {
    char callsign[20];
    size_t data_size;
    uint16_t width;
    uint16_t height;
    uint32_t revision;
} wsjtx_profile_image_info_t;

esp_err_t wsjtx_service_init(void);
esp_err_t wsjtx_service_start(double latitude, double longitude);
void wsjtx_service_set_location(double latitude, double longitude);
bool wsjtx_service_copy_latest(wsjtx_result_t *result);
bool wsjtx_service_get_listener(char *address, size_t address_size, uint16_t *port);
esp_err_t wsjtx_service_set_listener(const char *address, uint16_t port);
bool wsjtx_service_get_callbook(char *provider, size_t provider_size,
                                char *username, size_t username_size,
                                char *password, size_t password_size);
esp_err_t wsjtx_service_set_callbook(const char *provider, const char *username,
                                     const char *password);
bool wsjtx_service_get_profile_image_info(wsjtx_profile_image_info_t *info);
esp_err_t wsjtx_service_copy_profile_image(uint32_t revision, void *data, size_t size);
/* Independent on-demand card; never changes the contact selected by WSJT-X. */
esp_err_t wsjtx_service_request_profile(const char *callsign);
void wsjtx_service_release_profile(void);
bool wsjtx_service_copy_requested_profile(wsjtx_result_t *result);
