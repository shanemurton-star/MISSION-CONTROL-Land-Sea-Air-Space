#pragma once
#include <stdbool.h>
#include <stdio.h>

/* One-frequency Type 13 table. Caller owns stream and storage exclusively.
 * No FILE retained, allocation, locks, UI, or physical preset inference.
 * Verify the asset hash separately and use an unchanged file throughout.
 * Begin then step once per azimuth: a worker may yield between steps. */
typedef struct {
    long offset[360];
    double frequency_mhz;
    unsigned next_azimuth;
    unsigned rotation_degrees; /* integer truncation matches pinned reader */
    bool indexing, valid;
} hf_directional_antenna_t;
bool hf_directional_antenna_begin(hf_directional_antenna_t *, FILE *, double orientation_degrees);
bool hf_directional_antenna_step(hf_directional_antenna_t *, FILE *);
/* Only the file's declared frequency is accepted; do not reuse a single-band
 * pattern across unrelated ham bands. Query reads at most two 91-value rows. */
bool hf_directional_antenna_gain(const hf_directional_antenna_t *, FILE *,
    double frequency_mhz, double bearing_degrees, double elevation_degrees, double *gain);
