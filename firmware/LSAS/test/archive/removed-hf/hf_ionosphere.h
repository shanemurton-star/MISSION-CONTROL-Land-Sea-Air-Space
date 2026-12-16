#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

#define HF_ION_HOURS 24U
#define HF_ION_LONGITUDES 241U
#define HF_ION_LATITUDES 121U
#define HF_ION_SSN_LEVELS 2U

/* Official ITU ionosMM.bin layout. Caller owns the stream exclusively.
 * No allocation, locking or model calculation occurs here. */
bool hf_ionosphere_validate(FILE *file);
bool hf_ionosphere_read_block(FILE *file, unsigned map, unsigned ssn,
                              unsigned longitude, unsigned latitude,
                              float hours[HF_ION_HOURS]);

/* Enough for two complete 16-block control-point neighborhoods. FIFO bounds
 * storage and work; each loaded block serves all 24 hours. Caller-owned,
 * single-worker state: never share/copy it or close its stream while bound.
 * Rebind (even for the same FILE) whenever coefficient month/data changes. */
#define HF_ION_CACHE_BLOCKS 32U
typedef struct {
    float hours[HF_ION_HOURS];
    uint16_t longitude, latitude;
    uint8_t map, ssn;
    bool valid;
} hf_ionosphere_cache_entry_t;

typedef struct {
    FILE *file;
    hf_ionosphere_cache_entry_t entries[HF_ION_CACHE_BLOCKS];
    unsigned next;
    uint64_t hits, loads;
} hf_ionosphere_cache_t;

/* Binding clears previous values before validation, including on failure.
 * Owns no FILE and allocates nothing. Reads leave output/cache unchanged on
 * invalid arguments or I/O failure; counters count successful hits/loads. */
bool hf_ionosphere_cache_bind(hf_ionosphere_cache_t *cache, FILE *file);
bool hf_ionosphere_cache_value(hf_ionosphere_cache_t *cache, unsigned map,
                               unsigned ssn, unsigned longitude,
                               unsigned latitude, unsigned hour, float *value);

/* Reference-compatible P533 ionospheric interpolation, angles in radians.
 * SSN 0..160, hour 0..23. Preserves the pinned engine's grid increment and
 * quadrant fractions (do not substitute a different geographic algorithm).
 * Missing inputs abort with output unchanged; this is not a full forecast. */
typedef struct { double fo_f2, m3000_f2; } hf_ionosphere_parameters_t;
bool hf_ionosphere_parameters(hf_ionosphere_cache_t *cache, double latitude,
                              double longitude, unsigned hour, unsigned ssn,
                              hf_ionosphere_parameters_t *parameters);
