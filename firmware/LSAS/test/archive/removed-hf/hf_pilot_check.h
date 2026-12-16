#pragma once
#include "hf_request.h"
#include "hf_asset_verifier.h"
#include "hf_directional_antenna.h"

/* Diagnostic only: two pinned full-hemisphere 14.1 MHz dipoles at 10 m.
 * Not a propagation result or a production preset resolver. */
const hf_asset_descriptor_t *hf_pilot_descriptor(const hf_request_t *,bool rx);
bool hf_pilot_bearings(const hf_request_t *,double *tx,double *rx);
typedef struct {
    double bearing, gross[3], net[3]; /* samples at 10,30,60 deg; dBi minus loss */
    int16_t net_curve_cdb[91]; /* DISPLAY ONLY / 0..90 deg, floor -120 / cap40 dBi */
    double peak_net;
    unsigned peak_elevation;
} hf_pilot_samples_t;
/* Relevant diagnostic inputs only; date/hour/mode/power do not change an
 * antenna sample. Fieldwise (no padding comparison), false on invalid input. */
bool hf_pilot_inputs_match(const hf_request_t *,const hf_request_t *);
typedef struct {
    hf_asset_verifier_t verifier;
    hf_directional_antenna_t antenna;
} hf_pilot_workspace_t;
typedef enum { HF_PILOT_PASSED,HF_PILOT_INVALID,HF_PILOT_CORRUPT,
    HF_PILOT_FORMAT,HF_PILOT_INTERRUPTED } hf_pilot_status_t;
/* Exclusive immutable private buffer for entire call. Hash and parse consume
 * the SAME bytes, never a previously verified/reopened SD stream. Workspace
 * belongs off task stack. Output unchanged on every failure. No allocation of
 * pattern tables; fmemopen allocates only its small stream bookkeeping. */
hf_pilot_status_t hf_pilot_check(hf_pilot_workspace_t *,void *buffer,size_t bytes,
    const hf_request_t *,bool rx,hf_pilot_samples_t *,bool (*checkpoint)(void *),void *context);
