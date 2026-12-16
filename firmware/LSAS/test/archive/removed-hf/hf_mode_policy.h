#pragma once
#include <stdbool.h>

/* SNR-only planning profiles, not waveform decoder or interference models.
 * P.533 analog BCR uses SNR within BW; VOACAP uses dB-Hz. */
typedef struct {
    double bandwidth_hz;
    double required_snr_dbhz;
    double required_snr_db;
} hf_mode_policy_t;
bool hf_snr_from_dbhz(double required_dbhz, double bandwidth_hz, double *required_db);
/* Saved mode indices: SSB=0, CW=1. Digital modes fail closed until a
 * separately validated waveform policy exists. Does not enable forecasts. */
bool hf_mode_policy_prepare(unsigned saved_mode, hf_mode_policy_t *policy);
