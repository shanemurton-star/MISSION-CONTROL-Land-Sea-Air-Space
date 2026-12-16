#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Optional development build only; never publishes forecast data. */
void hf_diagnostic_start(void);
typedef enum { HF_ENGINE_IDLE,HF_ENGINE_QUEUED,HF_ENGINE_LOADING,HF_ENGINE_RUNNING,
    HF_ENGINE_PASSED,HF_ENGINE_FAILED,HF_ENGINE_SKIPPED,HF_ENGINE_CANCELLED } hf_engine_phase_t;
typedef struct {
    hf_engine_phase_t phase;
    bool directional,real_data;
    unsigned passed,total,case_index,stack_unused_bytes,abort_probes;
    uint32_t maximum_ms;
    int status;
} hf_engine_result_t;
void hf_diagnostic_copy(hf_engine_result_t *);
void hf_diagnostic_cancel(void);
