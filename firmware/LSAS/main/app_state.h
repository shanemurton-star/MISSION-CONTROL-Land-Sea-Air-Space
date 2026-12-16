#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define APP_STATE_SCHEMA_VERSION 7U
#define APP_LEAGUE_COUNT 6U
#define APP_POSTAL_CODE_LENGTH 10U
#define APP_LOCATION_NAME_LENGTH 40U
#define APP_MARITIME_FAVORITES_MAX 12U

typedef struct {
    uint32_t schema_version;
    bool wifi_ready;
    bool setup_complete;
    uint32_t sports_mask;
    uint32_t team_masks[APP_LEAGUE_COUNT];
    char postal_code[APP_POSTAL_CODE_LENGTH];
    char location_name[APP_LOCATION_NAME_LENGTH];
    double latitude;
    double longitude;
    bool use_fahrenheit;
    uint32_t favorite_vessel_mmsi[APP_MARITIME_FAVORITES_MAX];
    bool maritime_alerts_enabled;
    bool maritime_horn_enabled;
    uint32_t last_maritime_alert_mmsi;
    int64_t last_maritime_alert_utc;
    uint8_t speaker_volume;
    uint16_t favorite_alert_mask;
    uint16_t favorite_horn_mask;
    uint16_t favorite_camera_mask;
    uint8_t favorite_alert_lead_minutes[APP_MARITIME_FAVORITES_MAX];
} app_state_t;

esp_err_t app_state_init(void);
esp_err_t app_state_load(app_state_t *state);
esp_err_t app_state_save(const app_state_t *state);
esp_err_t app_state_clear_preferences(void);
