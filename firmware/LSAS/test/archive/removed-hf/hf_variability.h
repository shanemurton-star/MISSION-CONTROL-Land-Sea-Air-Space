#pragma once
#include <stdbool.h>
#include <stdio.h>

#define HF_VARIABILITY_VALUES (3U * 24U * 19U * 3U * 2U)
/* Caller-owned fixed block; future allocation belongs in PSRAM, not a stack.
 * Layout: season, local hour, latitude index, SSN range, lower/upper decile. */
typedef struct {
    double values[HF_VARIABILITY_VALUES];
    bool valid;
} hf_variability_t;

/* Reads pinned P1239-3 Decile Factors.txt layout; invalidates old contents
 * before loading. Partial arrays must not be used after failure. */
bool hf_variability_load(hf_variability_t *data, FILE *file);
bool hf_variability_load_checked(hf_variability_t *,FILE *,bool (*checkpoint)(void *),void *);
/* Latitude index 0..18 corresponds to 0..90 degrees in five-degree steps.
 * Reads leave output unchanged on failure. No interpolation here. */
bool hf_variability_value(const hf_variability_t *data, unsigned season,
                          unsigned hour, unsigned latitude, unsigned ssn_range,
                          unsigned decile, double *value);
