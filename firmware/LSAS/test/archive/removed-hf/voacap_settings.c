#include "voacap_settings.h"
#include "nvs.h"

esp_err_t voacap_settings_load(voacap_settings_t *s)
{
    if (!s) return ESP_ERR_INVALID_ARG;
    voacap_settings_defaults(s);
    nvs_handle_t handle;
    esp_err_t result = nvs_open("voacap", NVS_READONLY, &handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (result != ESP_OK) return result;
    voacap_settings_t saved = {0}; size_t size = sizeof(saved);
    result = nvs_get_blob(handle, "settings_v1", &saved, &size); nvs_close(handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (result != ESP_OK) return result;
    if (size != sizeof(saved) || !voacap_settings_valid(&saved, false)) return ESP_ERR_INVALID_ARG;
    *s = saved; return ESP_OK;
}

esp_err_t voacap_settings_save(const voacap_settings_t *s)
{
    if (!voacap_settings_valid(s, true)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open("voacap", NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_blob(handle, "settings_v1", s, sizeof(*s));
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle); return result;
}
