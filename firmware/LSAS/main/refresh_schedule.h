#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Small monotonic admission rule. Caller supplies synchronization; no wall
 * clock, allocations, timers, or tasks are owned here. */
typedef struct {
    bool running;
    int64_t next_attempt_us;
} refresh_schedule_t;

static inline bool refresh_schedule_try_start(refresh_schedule_t *schedule,
                                              int64_t now_us)
{
    if (schedule->running || now_us < schedule->next_attempt_us) return false;
    schedule->running = true;
    return true;
}

static inline void refresh_schedule_finish(refresh_schedule_t *schedule,
                                          int64_t now_us, int64_t delay_us)
{
    schedule->next_attempt_us = now_us + delay_us;
    schedule->running = false;
}
