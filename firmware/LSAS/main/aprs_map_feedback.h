#pragma once
#include <stdbool.h>

typedef enum {
    APRS_MAP_READY, APRS_MAP_LOADING, APRS_MAP_QUEUED, APRS_MAP_RETRY
} aprs_map_feedback_t;

/* UI feedback describes the desired frame, not merely any shared map frame.
 * A usable old map remains visible throughout loading/failure. */
static inline aprs_map_feedback_t aprs_map_feedback_state(bool displayed_matches,
                                                         bool target_matches,
                                                         bool loading, bool ready,
                                                         bool request_failed)
{
    if (displayed_matches) return APRS_MAP_READY;
    if (request_failed || (target_matches && !loading && !ready)) return APRS_MAP_RETRY;
    if (!target_matches && loading) return APRS_MAP_QUEUED;
    return APRS_MAP_LOADING;
}
