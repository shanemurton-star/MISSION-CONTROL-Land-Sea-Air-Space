#pragma once
#include "aprs_types.h"

typedef struct {
    aprs_status_t status;
    bool connected;
    uint16_t tracked, mobile;
    char last_call[APRS_CALLSIGN_LENGTH];
} aprs_overview_t;
/* Caller holds the service lock. Bounded, no allocations or I/O. */
bool aprs_overview_collect(const aprs_result_t *source, aprs_overview_t *out);
