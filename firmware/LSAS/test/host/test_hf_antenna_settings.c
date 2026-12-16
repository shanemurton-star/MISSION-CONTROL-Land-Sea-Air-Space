#include "hf_antenna_settings.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>
static hf_antenna_settings_t stored,pending;
static size_t blob_size=sizeof(stored);
static int opened,closed,writes;
static esp_err_t open_error,read_error,write_error,commit_error;
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h)
{ assert(!strcmp(name,"hf_antenna"));assert(mode==NVS_READONLY || mode==NVS_READWRITE);if(open_error)return open_error;*h=1;opened++;return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size)
{ assert(h==1 && !strcmp(key,"inputs_v1"));if(read_error)return read_error;assert(*size>=blob_size);memcpy(out,&stored,blob_size);*size=blob_size;return ESP_OK; }
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *in,size_t size)
{ assert(h==1 && !strcmp(key,"inputs_v1") && size==sizeof(stored));writes++;if(write_error)return write_error;memcpy(&pending,in,size);return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h)
{ assert(h==1);if(commit_error)return commit_error;stored=pending;return ESP_OK; }
void nvs_close(nvs_handle_t h){assert(h==1);closed++;}
int main(void)
{
    uint16_t out=999;char text[16];
    for(unsigned i=0;i<360;i++){snprintf(text,sizeof(text),"%u",i);assert(hf_antenna_bearing_parse(text,&out) && out==i);}
    for(unsigned i=0;i<=200;i++){snprintf(text,sizeof(text),"%u.%u",i/10,i%10);assert(hf_antenna_loss_parse(text,&out) && out==i);}
    const char *bad_bearing[]={"","360","999","0000","-1","+1","90.0"," 90","90 "};
    const char *bad_loss[]={"","20.1","21","999","-1","+1",".5","1.","1.00","1e1"," 0","0 ","nan"};
    for(unsigned i=0;i<sizeof(bad_bearing)/sizeof(*bad_bearing);i++){out=999;assert(!hf_antenna_bearing_parse(bad_bearing[i],&out) && out==999);}
    for(unsigned i=0;i<sizeof(bad_loss)/sizeof(*bad_loss);i++){out=999;assert(!hf_antenna_loss_parse(bad_loss[i],&out) && out==999);}
    assert(!hf_antenna_bearing_parse(NULL,&out));assert(!hf_antenna_bearing_parse("0",NULL));
    assert(!hf_antenna_loss_parse(NULL,&out));assert(!hf_antenna_loss_parse("0",NULL));
    assert(hf_antenna_loss_parse("0",&out) && out==0);assert(hf_antenna_loss_parse("20",&out) && out==200);
    hf_antenna_settings_t s;open_error=ESP_ERR_NVS_NOT_FOUND;
    assert(hf_antenna_settings_load(&s)==ESP_OK && !s.configured && !s.tx_ground && !s.rx_ground);
    assert(hf_antenna_settings_save(&s)==ESP_ERR_INVALID_ARG && !writes);
    open_error=0;read_error=ESP_ERR_NVS_NOT_FOUND;
    assert(hf_antenna_settings_load(&s)==ESP_OK && !s.configured);read_error=0;
    s.configured=1;s.tx_broadside=90;s.rx_broadside=270;s.tx_ground=1;s.rx_ground=2;s.tx_loss_tenths=15;s.rx_loss_tenths=0;
    assert(hf_antenna_settings_save(&s)==ESP_OK);
    hf_antenna_settings_t expected=s;memset(&s,0,sizeof(s));
    assert(hf_antenna_settings_load(&s)==ESP_OK && !memcmp(&s,&expected,sizeof(s)));
    s.tx_broadside=359;s.rx_broadside=0;s.tx_loss_tenths=200;
    assert(hf_antenna_settings_save(&s)==ESP_OK);
    assert(hf_antenna_settings_load(&expected)==ESP_OK && expected.tx_broadside==359 && expected.rx_loss_tenths==0);
    s.tx_ground=0;assert(hf_antenna_settings_save(&s)==ESP_ERR_INVALID_ARG);s.tx_ground=1;
    s.rx_ground=3;assert(!hf_antenna_settings_valid(&s));s.rx_ground=2;
    s.tx_broadside=360;assert(!hf_antenna_settings_valid(&s));s.tx_broadside=359;
    s.rx_loss_tenths=201;assert(!hf_antenna_settings_valid(&s));s.rx_loss_tenths=0;
    s.version=2;assert(!hf_antenna_settings_valid(&s));s.version=1;
    s.configured=2;assert(!hf_antenna_settings_valid(&s));s.configured=1;
    commit_error=123;assert(hf_antenna_settings_save(&s)==123);commit_error=0;
    write_error=124;assert(hf_antenna_settings_save(&s)==124);write_error=0;
    blob_size--;assert(hf_antenna_settings_load(&s)==ESP_ERR_INVALID_ARG && !s.configured);blob_size=sizeof(stored);
    stored.version=2;assert(hf_antenna_settings_load(&s)==ESP_ERR_INVALID_ARG && !s.configured);
    read_error=126;assert(hf_antenna_settings_load(&s)==126 && !s.configured);read_error=0;
    open_error=125;assert(hf_antenna_settings_load(&s)==125 && !s.configured);
    assert(hf_antenna_settings_save(NULL)==ESP_ERR_INVALID_ARG);assert(hf_antenna_settings_load(NULL)==ESP_ERR_INVALID_ARG);
    assert(opened==closed);
    puts("Antenna settings: 360 bearings, 201 losses, strict parsing, inactive defaults, NVS round trip/errors passed.");
}
