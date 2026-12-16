#pragma once

#include "aircraft_service.h"

typedef struct {
    char hex[9];
    size_t index;
    uint32_t snapshot_revision;
} aircraft_target_binding_t;

bool aircraft_view_bind(aircraft_target_binding_t *binding,
                        const aircraft_result_t *result, size_t index);
/* Stable identity across roster reordering. Unidentified records may only be
 * resolved in the exact snapshot they were drawn from. SIZE_MAX = absent. */
size_t aircraft_view_resolve(const aircraft_target_binding_t *binding,
                             const aircraft_result_t *result);
