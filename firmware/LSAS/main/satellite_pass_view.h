#pragma once
#include "satellite_service.h"
#include <stddef.h>

/* Current position is independent of whether next-pass prediction succeeded. */
bool satellite_pass_in_progress(const satellite_record_t *satellite);
typedef struct { unsigned overhead; int active_index, next_index; } satellite_overview_t;
/* Current passes remain visible even if the next-pass prediction failed. */
satellite_overview_t satellite_overview_collect(const satellite_snapshot_t *snapshot,uint32_t now);
/* Fixed-size, allocation-free list: active highest elevation first, then
 * future passes by AOS. Stable ties retain roster order. */
size_t satellite_pass_order(const satellite_snapshot_t *snapshot, uint32_t now,
                            uint8_t order[SATELLITE_COUNT]);
