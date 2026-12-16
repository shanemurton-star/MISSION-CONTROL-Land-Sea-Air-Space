#pragma once
#include "pota_service.h"
/* Nonblocking UI request/acquire. All decoding and SD I/O is worker-owned.
 * Output is immutable RGB565, with original generation-owned geometry. */
bool aprs_map_style_acquire(uint32_t generation, pota_map_result_t *,
                            pota_map_lease_t **);

void aprs_map_style_discard(void);
/* One immutable frame may survive navigation for 30 s; maintenance releases it. */
void aprs_map_style_pause(void);
void aprs_map_style_maintenance(void);

void aprs_map_style_feedback(char *,size_t);
