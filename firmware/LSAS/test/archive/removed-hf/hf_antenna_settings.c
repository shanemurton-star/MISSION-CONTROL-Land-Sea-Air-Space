#include "hf_antenna_settings.h"
#include "nvs.h"
esp_err_t hf_antenna_settings_load(hf_antenna_settings_t *s)
{
    if(!s) return ESP_ERR_INVALID_ARG;
    hf_antenna_settings_defaults(s);
    nvs_handle_t handle;esp_err_t result=nvs_open("hf_antenna",NVS_READONLY,&handle);
    if(result==ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if(result!=ESP_OK) return result;
    hf_antenna_settings_t saved={0};size_t size=sizeof(saved);
    result=nvs_get_blob(handle,"inputs_v1",&saved,&size);nvs_close(handle);
    if(result==ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if(result!=ESP_OK) return result;
    if(size!=sizeof(saved) || !hf_antenna_settings_valid(&saved)) return ESP_ERR_INVALID_ARG;
    *s=saved;return ESP_OK;
}
esp_err_t hf_antenna_settings_save(const hf_antenna_settings_t *s)
{
    if(!hf_antenna_settings_valid(s) || !s->configured) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;esp_err_t result=nvs_open("hf_antenna",NVS_READWRITE,&handle);
    if(result!=ESP_OK) return result;
    result=nvs_set_blob(handle,"inputs_v1",s,sizeof(*s));
    if(result==ESP_OK) result=nvs_commit(handle);
    nvs_close(handle);return result;
}
