#pragma once
#include "hf_cell_plan.h"
#include <stdint.h>
typedef enum { HF_PROBE_IDLE,HF_PROBE_QUEUED,HF_PROBE_LOADING,HF_PROBE_RUNNING,
    HF_PROBE_PASSED,HF_PROBE_FAILED,HF_PROBE_CANCELLED,HF_PROBE_STALE,HF_PROBE_DEFERRED } hf_probe_phase_t;
enum { HF_PROBE_SAMPLES=24 };
typedef struct {
    unsigned hour;
    double distance_km,bmuf_mhz,snr_db,power_dbw,bcr_percent;
} hf_probe_sample_t;
typedef struct {
    hf_probe_phase_t phase;
    uint64_t generation;
    hf_request_t request;
    double distance_km,bmuf_mhz,snr_db,power_dbw,bcr_percent;
    uint32_t elapsed_ms,calculation_ms,stack_unused;
    int engine_status;
    bool busy;
    bool cache_hit,cache_retained;
    bool batch;
    unsigned sample_count;
    hf_probe_sample_t samples[HF_PROBE_SAMPLES];
    char stage[64];
} hf_probe_result_t;
/* On-demand experimental model; no startup job or NVS writes. */
esp_err_t hf_cell_probe_start(const hf_request_t *request);
/* Same-month UTC hours 00..23. Atomic experimental 20m day snapshot. */
esp_err_t hf_cell_probe_start_batch(const hf_request_t *request);
void hf_cell_probe_copy(hf_probe_result_t *out);
void hf_cell_probe_cancel(void);
/* Invalidates completed/in-flight output; older generations cannot publish. */
void hf_cell_probe_invalidate(void);
