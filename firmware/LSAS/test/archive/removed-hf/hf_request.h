#pragma once
#include "voacap_settings.h"
#include "hf_model_settings.h"
#include "hf_antenna_settings.h"
#include <time.h>

/* Immutable input snapshot for a future single-cell background job. This
 * prepares inputs only: no model data reads or propagation calculations. */
typedef struct {
    voacap_settings_t settings;
    double tx_latitude, tx_longitude, rx_latitude, rx_longitude; /* degrees */
    double frequency_mhz, tx_power_dbkw;
    unsigned year, month, hour, band; /* month 1..12, UTC hour 0..23 */
    bool station_grid_used;
    hf_model_settings_t environment;
    hf_antenna_settings_t antenna_inputs;
} hf_request_t;

typedef enum {
    HF_REQUEST_OK, HF_REQUEST_SETTINGS, HF_REQUEST_STATION,
    HF_REQUEST_CLOCK, HF_REQUEST_CELL, HF_REQUEST_SAME_LOCATION
} hf_request_status_t;

/* Band order matches the HF chart: 80,40,30,20,17,15,12,10 m.
 * A nonempty station locator takes precedence over ZIP coordinates; invalid
 * explicit locators never silently fall back. Output unchanged on failure.
 * Antenna and mode remain saved inputs, NOT calibrated model parameters. */
hf_request_status_t hf_request_prepare(const voacap_settings_t *settings,
    const char *station_grid, double fallback_latitude, double fallback_longitude,
    time_t utc_date, unsigned band, unsigned hour, hf_request_t *request);
const char *hf_request_status_text(hf_request_status_t status);
/* Single source of representative chart frequencies; unchanged on failure. */
bool hf_request_frequency(unsigned band,double *frequency_mhz);
/* Attaches explicitly configured SSN/noise; unchanged on failure. Still does
 * not calibrate antennas or supply mode-specific model thresholds. */
bool hf_request_set_environment(hf_request_t *request,const hf_model_settings_t *settings);
/* Explicit planning assumptions only; request unchanged on invalid/inactive inputs. */
bool hf_request_set_antenna_inputs(hf_request_t *request,const hf_antenna_settings_t *settings);
