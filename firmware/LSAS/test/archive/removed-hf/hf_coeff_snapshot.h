#pragma once
#include "hf_asset_verifier.h"
#include "hf_ionosphere.h"
#include "hf_noise_data.h"
#include "hf_variability.h"
/* Zero-initialize, place in PSRAM. Caller exclusively owns three immutable
 * buffers throughout this owner's lifetime. No allocation or SD access here.
 * Fixed catalog/month only; verification and model reads use the SAME bytes. */
typedef struct {
    FILE *streams[3];
    hf_asset_verifier_t verifier;
    hf_ionosphere_cache_t map;
    hf_noise_data_t noise;
    hf_variability_t variation;
    unsigned month,verified;
    bool valid;
} hf_coeff_snapshot_t;
typedef enum { HF_COEFF_OK,HF_COEFF_INVALID,HF_COEFF_CORRUPT,
               HF_COEFF_FORMAT,HF_COEFF_INTERRUPTED } hf_coeff_status_t;
hf_coeff_status_t hf_coeff_snapshot_open(hf_coeff_snapshot_t *,unsigned month,
    void *const buffers[3],const size_t sizes[3],bool (*checkpoint)(void *),void *);
void hf_coeff_snapshot_close(hf_coeff_snapshot_t *);
