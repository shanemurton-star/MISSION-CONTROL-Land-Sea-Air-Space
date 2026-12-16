#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Separate namespace: existing saved path/antenna/mode blob stays unchanged.
 * Defaults are inactive. SSN is manual 12-month smoothed R12, never inferred
 * from daily flux. Existing saved numbers are preserved, not reinterpreted
 * or automatically replaced. */
typedef struct {
    uint32_t version;
    uint16_t ssn;
    uint8_t noise; /* P372: city, residential, rural, quiet rural */
    uint8_t configured;
} hf_model_settings_t;
static inline void hf_model_settings_defaults(hf_model_settings_t *settings)
{ memset(settings,0,sizeof(*settings)); settings->version=1; settings->noise=1; }
static inline bool hf_model_settings_valid(const hf_model_settings_t *settings)
{ return settings && settings->version==1 && settings->ssn<=160 && settings->noise<=3 && settings->configured<=1; }
/* Empty text is not zero; explicit "0" is a legitimate minimum input. */
static inline bool hf_model_ssn_parse(const char *text,uint16_t *ssn)
{
    if(!text || !text[0] || !ssn) return false;
    unsigned value=0, digits=0;
    for(const char *p=text;*p;p++) {
        if(*p<'0' || *p>'9' || ++digits>3) return false;
        value=value*10+(unsigned)(*p-'0');
    }
    if(value>160) return false;
    *ssn=(uint16_t)value; return true;
}
esp_err_t hf_model_settings_load(hf_model_settings_t *settings);
esp_err_t hf_model_settings_save(const hf_model_settings_t *settings);
