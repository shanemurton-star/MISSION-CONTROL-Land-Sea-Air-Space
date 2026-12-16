#include <string.h>
#include "app_state.h"
#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define STATE_NAMESPACE "app_state"
#define STATE_KEY "state_v1"
static const char *TAG = "app_state";

static void set_defaults(app_state_t *state)
{
    memset(state, 0, sizeof(*state));
    state->schema_version = APP_STATE_SCHEMA_VERSION;
    strlcpy(state->postal_code, "48442", sizeof(state->postal_code));
    strlcpy(state->location_name, "Holly, MI", sizeof(state->location_name));
    state->latitude = 42.7900;
    state->longitude = -83.6300;
    state->use_fahrenheit = true;
    state->speaker_volume = 80;
    for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i)
        state->favorite_alert_lead_minutes[i] = 15;
}

esp_err_t app_state_init(void)
{
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES ||
        result == ESP_ERR_NVS_NOT_ENOUGH_SPACE ||
        result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS cannot be mounted (%s); recovering preferences storage",
                 esp_err_to_name(result));
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), "app_state", "NVS erase failed");
        result = nvs_flash_init();
    }
    return result;
}

esp_err_t app_state_load(app_state_t *state)
{
    if (!state) return ESP_ERR_INVALID_ARG;
    set_defaults(state);

    nvs_handle_t handle;
    esp_err_t result = nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (result != ESP_OK) return result;
    size_t size = 0;
    result = nvs_get_blob(handle, STATE_KEY, NULL, &size);
    if (result == ESP_OK && size == sizeof(*state))
        result = nvs_get_blob(handle, STATE_KEY, state, &size);
    nvs_close(handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        set_defaults(state);
        return ESP_OK;
    }
    if (result != ESP_OK || size != sizeof(*state) ||
        state->schema_version != APP_STATE_SCHEMA_VERSION) {
        /* Preserve deployed setup as the preferences schema grows. */
        typedef struct {
            uint32_t schema_version;
            bool wifi_ready;
            bool setup_complete;
            uint32_t sports_mask;
            uint32_t team_masks[APP_LEAGUE_COUNT];
        } legacy_state_v1_t;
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
        } legacy_state_v2_t;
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
        } legacy_state_v3_t;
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
        } legacy_state_v4_t;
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
        } legacy_state_v5_t;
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
        } legacy_state_v6_t;
        legacy_state_v1_t old = {0};
        legacy_state_v2_t old_v2 = {0};
        legacy_state_v3_t old_v3 = {0};
        legacy_state_v4_t old_v4 = {0};
        legacy_state_v5_t old_v5 = {0};
        legacy_state_v6_t old_v6 = {0};
        bool migrated = false;
        bool migrated_v2 = false;
        bool migrated_v3 = false;
        bool migrated_v4 = false;
        bool migrated_v5 = false;
        bool migrated_v6 = false;
        if (size == sizeof(old) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old);
            if (nvs_get_blob(handle, STATE_KEY, &old, &old_size) == ESP_OK &&
                old.schema_version == 1) migrated = true;
            nvs_close(handle);
        }
        if (size == sizeof(old_v2) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old_v2);
            if (nvs_get_blob(handle, STATE_KEY, &old_v2, &old_size) == ESP_OK &&
                old_v2.schema_version == 2) migrated_v2 = true;
            nvs_close(handle);
        }
        if (size == sizeof(old_v3) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old_v3);
            if (nvs_get_blob(handle, STATE_KEY, &old_v3, &old_size) == ESP_OK &&
                old_v3.schema_version == 3) migrated_v3 = true;
            nvs_close(handle);
        }
        if (size == sizeof(old_v4) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old_v4);
            if (nvs_get_blob(handle, STATE_KEY, &old_v4, &old_size) == ESP_OK &&
                old_v4.schema_version == 4) migrated_v4 = true;
            nvs_close(handle);
        }
        if (size == sizeof(old_v5) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old_v5);
            if (nvs_get_blob(handle, STATE_KEY, &old_v5, &old_size) == ESP_OK &&
                old_v5.schema_version == 5) migrated_v5 = true;
            nvs_close(handle);
        }
        if (size == sizeof(old_v6) && nvs_open(STATE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
            size_t old_size = sizeof(old_v6);
            if (nvs_get_blob(handle, STATE_KEY, &old_v6, &old_size) == ESP_OK &&
                old_v6.schema_version == 6) migrated_v6 = true;
            nvs_close(handle);
        }
        set_defaults(state);
        if (migrated_v6) {
            state->wifi_ready = old_v6.wifi_ready;
            state->setup_complete = old_v6.setup_complete;
            state->sports_mask = old_v6.sports_mask;
            memcpy(state->team_masks, old_v6.team_masks, sizeof(old_v6.team_masks));
            strlcpy(state->postal_code, old_v6.postal_code, sizeof(state->postal_code));
            strlcpy(state->location_name, old_v6.location_name, sizeof(state->location_name));
            state->latitude = old_v6.latitude; state->longitude = old_v6.longitude;
            state->use_fahrenheit = old_v6.use_fahrenheit;
            memcpy(state->favorite_vessel_mmsi, old_v6.favorite_vessel_mmsi,
                   sizeof(state->favorite_vessel_mmsi));
            state->maritime_alerts_enabled = old_v6.maritime_alerts_enabled;
            state->maritime_horn_enabled = old_v6.maritime_horn_enabled;
            state->last_maritime_alert_mmsi = old_v6.last_maritime_alert_mmsi;
            state->last_maritime_alert_utc = old_v6.last_maritime_alert_utc;
            state->speaker_volume = old_v6.speaker_volume;
            for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i) {
                if (!state->favorite_vessel_mmsi[i]) continue;
                state->favorite_alert_mask |= (1U << i);
                state->favorite_camera_mask |= (1U << i);
                if (state->maritime_horn_enabled) state->favorite_horn_mask |= (1U << i);
            }
            return app_state_save(state);
        }
        if (migrated_v5) {
            state->wifi_ready = old_v5.wifi_ready;
            state->setup_complete = old_v5.setup_complete;
            state->sports_mask = old_v5.sports_mask;
            memcpy(state->team_masks, old_v5.team_masks, sizeof(old_v5.team_masks));
            strlcpy(state->postal_code, old_v5.postal_code, sizeof(state->postal_code));
            strlcpy(state->location_name, old_v5.location_name, sizeof(state->location_name));
            state->latitude = old_v5.latitude;
            state->longitude = old_v5.longitude;
            state->use_fahrenheit = old_v5.use_fahrenheit;
            memcpy(state->favorite_vessel_mmsi, old_v5.favorite_vessel_mmsi,
                   sizeof(state->favorite_vessel_mmsi));
            state->maritime_alerts_enabled = old_v5.maritime_alerts_enabled;
            state->maritime_horn_enabled = old_v5.maritime_horn_enabled;
            state->last_maritime_alert_mmsi = old_v5.last_maritime_alert_mmsi;
            state->last_maritime_alert_utc = old_v5.last_maritime_alert_utc;
            return app_state_save(state);
        }
        if (migrated_v4) {
            state->wifi_ready = old_v4.wifi_ready;
            state->setup_complete = old_v4.setup_complete;
            state->sports_mask = old_v4.sports_mask;
            memcpy(state->team_masks, old_v4.team_masks, sizeof(old_v4.team_masks));
            strlcpy(state->postal_code, old_v4.postal_code, sizeof(state->postal_code));
            strlcpy(state->location_name, old_v4.location_name, sizeof(state->location_name));
            state->latitude = old_v4.latitude;
            state->longitude = old_v4.longitude;
            state->use_fahrenheit = old_v4.use_fahrenheit;
            memcpy(state->favorite_vessel_mmsi, old_v4.favorite_vessel_mmsi,
                   sizeof(state->favorite_vessel_mmsi));
            return app_state_save(state);
        }
        if (migrated_v3) {
            state->wifi_ready = old_v3.wifi_ready;
            state->setup_complete = old_v3.setup_complete;
            state->sports_mask = old_v3.sports_mask;
            memcpy(state->team_masks, old_v3.team_masks, sizeof(old_v3.team_masks));
            strlcpy(state->postal_code, old_v3.postal_code, sizeof(state->postal_code));
            strlcpy(state->location_name, old_v3.location_name, sizeof(state->location_name));
            state->latitude = old_v3.latitude;
            state->longitude = old_v3.longitude;
            state->use_fahrenheit = old_v3.use_fahrenheit;
            return app_state_save(state);
        }
        if (migrated_v2) {
            state->wifi_ready = old_v2.wifi_ready;
            state->setup_complete = old_v2.setup_complete;
            state->sports_mask = old_v2.sports_mask;
            memcpy(state->team_masks, old_v2.team_masks, sizeof(old_v2.team_masks));
            strlcpy(state->postal_code, old_v2.postal_code, sizeof(state->postal_code));
            strlcpy(state->location_name, old_v2.location_name, sizeof(state->location_name));
            state->latitude = old_v2.latitude;
            state->longitude = old_v2.longitude;
            return app_state_save(state);
        }
        if (migrated) {
            state->wifi_ready = old.wifi_ready;
            state->setup_complete = old.setup_complete;
            state->sports_mask = old.sports_mask;
            memcpy(state->team_masks, old.team_masks, sizeof(old.team_masks));
            return app_state_save(state);
        }
        return ESP_OK;
    }
    return ESP_OK;
}

esp_err_t app_state_save(const app_state_t *state)
{
    if (!state || state->schema_version != APP_STATE_SCHEMA_VERSION)
        return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    ESP_RETURN_ON_ERROR(nvs_open(STATE_NAMESPACE, NVS_READWRITE, &handle),
                        "app_state", "NVS open failed");
    esp_err_t result = nvs_set_blob(handle, STATE_KEY, state, sizeof(*state));
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    return result;
}

esp_err_t app_state_clear_preferences(void)
{
    nvs_handle_t handle;
    ESP_RETURN_ON_ERROR(nvs_open(STATE_NAMESPACE, NVS_READWRITE, &handle),
                        "app_state", "NVS open failed");
    esp_err_t result = nvs_erase_key(handle, STATE_KEY);
    if (result == ESP_ERR_NVS_NOT_FOUND) result = ESP_OK;
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    return result;
}
