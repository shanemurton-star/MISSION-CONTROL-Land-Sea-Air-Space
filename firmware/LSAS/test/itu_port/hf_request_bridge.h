#pragma once
#include "hf_port.h"
#include "hf_cell_plan.h"
/* Preserves caller-owned model pointers. Failure leaves the path untouched. */
bool hf_request_bind_path(const hf_request_t *request,struct PathData *path);
