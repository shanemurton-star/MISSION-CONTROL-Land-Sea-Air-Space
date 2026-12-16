#pragma once
/* Pilot geometry coverage only. Never grants permission to calculate or use SD assets. */
typedef enum {
    HF_ANTENNA_INVALID, HF_ANTENNA_TYPE_PENDING, HF_ANTENNA_BAND_PENDING,
    HF_ANTENNA_HEIGHT_PENDING, HF_ANTENNA_DIRECTIONAL_PILOT
} hf_antenna_model_status_t;
/* Saved types: 0 dipole, 1 vertical, 2 Yagi. Height is physical metres;
 * exact frequency required. No interpolation/nearest band/height fallback. */
hf_antenna_model_status_t hf_antenna_model_match(unsigned type,unsigned height,double frequency_mhz);
const char *hf_antenna_model_status_text(hf_antenna_model_status_t status);
