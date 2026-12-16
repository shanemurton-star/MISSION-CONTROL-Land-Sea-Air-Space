#include "hf_model_settings.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>
static hf_model_settings_t stored, pending;
static size_t blob_size=sizeof(stored);
static int opened, closed, writes;
static esp_err_t open_error, read_error, write_error, commit_error;
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *handle)
{
    assert(!strcmp(name,"hf_model")); assert(mode==NVS_READONLY || mode==NVS_READWRITE);
    if(open_error) return open_error;
    *handle=1; opened++; return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size)
{
    assert(h==1 && !strcmp(key,"inputs_v1"));
    if(read_error) return read_error;
    assert(*size>=blob_size); memcpy(out,&stored,blob_size); *size=blob_size; return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *in,size_t size)
{
    assert(h==1 && !strcmp(key,"inputs_v1") && size==sizeof(stored)); writes++;
    if(write_error) return write_error;
    memcpy(&pending,in,size); return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{ assert(h==1); if(commit_error) return commit_error; stored=pending; return ESP_OK; }
void nvs_close(nvs_handle_t h) { assert(h==1); closed++; }
int main(void)
{
    hf_model_settings_t config;
    open_error=ESP_ERR_NVS_NOT_FOUND;
    assert(hf_model_settings_load(&config)==ESP_OK && !config.configured);
    open_error=0; read_error=ESP_ERR_NVS_NOT_FOUND;
    assert(hf_model_settings_load(&config)==ESP_OK && !config.configured);
    assert(hf_model_settings_save(&config)==ESP_ERR_INVALID_ARG && writes==0);
    read_error=0; config.configured=1; config.ssn=80; config.noise=2;
    assert(hf_model_settings_save(&config)==ESP_OK);
    memset(&config,0,sizeof(config));
    assert(hf_model_settings_load(&config)==ESP_OK && config.ssn==80 && config.noise==2 && config.configured);
    hf_model_settings_t previous=stored;
    config.ssn=100; commit_error=123;
    assert(hf_model_settings_save(&config)==123 && !memcmp(&stored,&previous,sizeof(stored)));
    commit_error=0; write_error=124;
    assert(hf_model_settings_save(&config)==124);
    write_error=0; blob_size--;
    assert(hf_model_settings_load(&config)==ESP_ERR_INVALID_ARG && !config.configured);
    blob_size=sizeof(stored); stored.noise=4;
    assert(hf_model_settings_load(&config)==ESP_ERR_INVALID_ARG && !config.configured);
    open_error=125;
    assert(hf_model_settings_load(&config)==125 && !config.configured);
    assert(hf_model_settings_save(NULL)==ESP_ERR_INVALID_ARG);
    assert(hf_model_settings_load(NULL)==ESP_ERR_INVALID_ARG);
    assert(opened==closed);
    puts("HF model settings: round trip, inactive defaults, malformed blobs and save errors passed (mock NVS).");
}
