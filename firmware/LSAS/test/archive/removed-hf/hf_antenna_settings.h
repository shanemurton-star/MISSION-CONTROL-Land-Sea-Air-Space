#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Independent versioned NVS blob; existing path/environment settings untouched.
 * Bearing means model BROADSIDE in true degrees, not dipole wire direction.
 * Ground: 0 unselected, 1 modeled soil eps13/0.005S/m, 2 ideal PEC.
 * Loss inputs are positive total feedline+mismatch losses in tenths of dB.
 * These are explicit planning inputs, not measured or active forecasts. */
typedef struct {
    uint32_t version;
    uint16_t tx_broadside,rx_broadside,tx_loss_tenths,rx_loss_tenths;
    uint8_t tx_ground,rx_ground,configured;
} hf_antenna_settings_t;
static inline void hf_antenna_settings_defaults(hf_antenna_settings_t *s)
{ memset(s,0,sizeof(*s));s->version=1; }
static inline bool hf_antenna_settings_valid(const hf_antenna_settings_t *s)
{
    return s && s->version==1 && s->tx_broadside<=359 && s->rx_broadside<=359 &&
        s->tx_loss_tenths<=200 && s->rx_loss_tenths<=200 && s->tx_ground<=2 &&
        s->rx_ground<=2 && s->configured<=1 && (!s->configured || (s->tx_ground && s->rx_ground));
}
static inline bool hf_antenna_bearing_parse(const char *text,uint16_t *out)
{
    if(!text || !out || !text[0]) return false;
    unsigned value=0,n=0;
    for(const char *p=text;*p;p++) {
        if(*p<'0' || *p>'9' || ++n>3) return false;
        value=value*10+(unsigned)(*p-'0');
    }
    if(value>359) return false;
    *out=(uint16_t)value;return true;
}
static inline bool hf_antenna_loss_parse(const char *text,uint16_t *out)
{
    if(!text || !out || !text[0]) return false;
    unsigned value=0,n=0;const char *p=text;
    while(*p>='0' && *p<='9') {
        if(++n>2) return false;
        value=value*10+(unsigned)(*p++-'0');
    }
    if(!n) return false;
    value*=10;
    if(*p=='.') {
        p++;if(*p<'0' || *p>'9') return false;
        value+=(unsigned)(*p++-'0');
    }
    if(*p || value>200) return false;
    *out=(uint16_t)value;return true;
}
esp_err_t hf_antenna_settings_load(hf_antenna_settings_t *settings);
esp_err_t hf_antenna_settings_save(const hf_antenna_settings_t *settings);
