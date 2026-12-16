#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Cache restoration only. A successful live fetch must not be rejected when
 * SNTP corrects the wall clock backwards. Callers must validate cache schema
 * and query identity before using this policy. Unknown/equal timestamps never
 * displace an existing RAM result: disk is a fallback, not an authority. */
static inline bool snapshot_cache_should_restore(bool have_current,
                                                int64_t current_time,
                                                int64_t cached_time)
{
    if (!have_current) return true;
    return current_time > 0 && cached_time > current_time;
}
