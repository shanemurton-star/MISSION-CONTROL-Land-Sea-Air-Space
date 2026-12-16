#pragma once
#include "hf_port.h"
#include <stdint.h>

/* Read-only virtual October map containing only traced diagnostic blocks.
 * NOT an SD backend or a general forecast asset. Unknown reads fail closed. */
typedef struct {
    const unsigned char *samples, *records;
    unsigned record_count, sample_count;
    long position;
    bool directional;
} hf_fixture_t;
/* Fixed development-only profile, independent of station settings. */
#define HF_FIXTURE_TX_ROTATION 37U
#define HF_FIXTURE_RX_ROTATION 203U
#define HF_FIXTURE_TX_LOSS 13U
#define HF_FIXTURE_RX_LOSS 27U
FILE *hf_fixture_open(hf_fixture_t *fixture, const unsigned char *data, size_t size,
                      hf_noise_data_t *noise, hf_variability_t *variation);
bool hf_fixture_case(const hf_fixture_t *fixture, unsigned index, struct PathData *path,
                     double expected[7]);
