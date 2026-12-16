#include "hf_model_settings.h"
#include "nvs.h"

esp_err_t hf_model_settings_load(hf_model_settings_t *settings)
{
    if(!settings) return ESP_ERR_INVALID_ARG;
    hf_model_settings_defaults(settings);
    nvs_handle_t handle;
    esp_err_t result=nvs_open("hf_model",NVS_READONLY,&handle);
    if(result==ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if(result!=ESP_OK) return result;
    hf_model_settings_t saved={0}; size_t size=sizeof(saved);
    result=nvs_get_blob(handle,"inputs_v1",&saved,&size); nvs_close(handle);
    if(result==ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if(result!=ESP_OK) return result;
    if(size!=sizeof(saved) || !hf_model_settings_valid(&saved)) return ESP_ERR_INVALID_ARG;
    *settings=saved; return ESP_OK;
}
esp_err_t hf_model_settings_save(const hf_model_settings_t *settings)
{
    if(!hf_model_settings_valid(settings) || !settings->configured) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result=nvs_open("hf_model",NVS_READWRITE,&handle);
    if(result!=ESP_OK) return result;
    result=nvs_set_blob(handle,"inputs_v1",settings,sizeof(*settings));
    if(result==ESP_OK) result=nvs_commit(handle);
    nvs_close(handle); return result;
}
