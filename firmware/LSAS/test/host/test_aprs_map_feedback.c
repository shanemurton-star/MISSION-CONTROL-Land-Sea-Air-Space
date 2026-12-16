#include "aprs_map_feedback.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(aprs_map_feedback_state(true, false, true, false, false) == APRS_MAP_READY);
    assert(aprs_map_feedback_state(false, true, true, false, false) == APRS_MAP_LOADING);
    assert(aprs_map_feedback_state(false, false, true, false, false) == APRS_MAP_QUEUED);
    assert(aprs_map_feedback_state(false, true, false, false, false) == APRS_MAP_RETRY);
    assert(aprs_map_feedback_state(false, false, false, true, true) == APRS_MAP_RETRY);
    assert(aprs_map_feedback_state(false, true, false, true, false) == APRS_MAP_LOADING);
    assert(aprs_map_feedback_state(false, false, false, true, false) == APRS_MAP_LOADING);
    assert(aprs_map_feedback_state(true, true, false, true, true) == APRS_MAP_READY);
    puts("APRS map feedback tests passed: visible frame, queued view, loading, failure and recovery.");
    return 0;
}
