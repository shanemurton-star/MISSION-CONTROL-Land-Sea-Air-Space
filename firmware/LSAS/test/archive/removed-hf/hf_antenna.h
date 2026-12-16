#pragma once
#include <stdbool.h>
#include <stdio.h>

/* Compact official Type 14 axisymmetric pattern; NOT a directional Type 13
 * pattern. No mapping from existing antenna-type/height settings yet. */
typedef struct {
    double frequencies[30];
    double gain[30][91];
    bool valid;
} hf_antenna_t;

/* Caller-owned PSRAM storage. No allocations; failed load invalidates data.
 * Official asset hashes must be checked separately. */
bool hf_antenna_load_type14(hf_antenna_t *antenna, FILE *file);
/* Nearest frequency, first match on ties, matching the pinned reference.
 * Bearing 0..360 and elevation 0..90 in degrees. Preserves reference
 * bilinear operation order even though all azimuth samples are equal. */
bool hf_antenna_gain(const hf_antenna_t *antenna, double frequency_mhz,
                     double bearing_degrees, double elevation_degrees, double *gain);
