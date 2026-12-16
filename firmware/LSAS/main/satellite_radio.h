#pragma once
#include <stdint.h>
typedef struct {
    uint32_t catalog;
    const char *role;
    const char *radio;
    const char *notes;
    const char *source;
} satellite_radio_profile_t;
/* Built-in reference, not live transmitter status or Doppler-corrected tuning. */
const satellite_radio_profile_t *satellite_radio_profile(uint32_t catalog);
