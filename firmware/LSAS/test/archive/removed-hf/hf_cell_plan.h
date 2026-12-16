#pragma once
#include "hf_request.h"
#include "hf_mode_policy.h"

/* Strict single-cell admission. No file reads, defaults or model execution. */
typedef enum {
    HF_CELL_READY, HF_CELL_INPUT, HF_CELL_ENVIRONMENT, HF_CELL_MODE, HF_CELL_ANTENNA
} hf_cell_status_t;
hf_cell_status_t hf_cell_validate(const hf_request_t *request);
const char *hf_cell_status_text(hf_cell_status_t status);
/* Semantic comparison: never compare structure padding or pointer identity. */
bool hf_cell_inputs_equal(const hf_request_t *a,const hf_request_t *b);
