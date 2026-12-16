#include "aircraft_view_model.h"
#include <string.h>
#include <strings.h>

bool aircraft_view_bind(aircraft_target_binding_t *binding,
                        const aircraft_result_t *result, size_t index)
{
    if (!binding) return false;
    memset(binding, 0, sizeof(*binding));
    binding->index = SIZE_MAX;
    if (!result || index >= result->snapshot.target_count || index >= AIRCRAFT_MAX_TARGETS)
        return false;
    const char *hex = result->snapshot.targets[index].hex;
    if (!memchr(hex, '\0', sizeof(binding->hex))) return false;
    memcpy(binding->hex, hex, sizeof(binding->hex));
    binding->index = index;
    binding->snapshot_revision = result->snapshot_revision;
    return true;
}

size_t aircraft_view_resolve(const aircraft_target_binding_t *binding,
                             const aircraft_result_t *result)
{
    if (!binding || !result || binding->index == SIZE_MAX ||
        !memchr(binding->hex, '\0', sizeof(binding->hex))) return SIZE_MAX;
    size_t count = result->snapshot.target_count;
    if (count > AIRCRAFT_MAX_TARGETS) count = AIRCRAFT_MAX_TARGETS;
    if (!binding->hex[0])
        return binding->snapshot_revision == result->snapshot_revision && binding->index < count ?
               binding->index : SIZE_MAX;
    for (size_t i = 0; i < count; ++i)
        if (!strncasecmp(binding->hex, result->snapshot.targets[i].hex, sizeof(binding->hex)))
            return i;
    return SIZE_MAX;
}
