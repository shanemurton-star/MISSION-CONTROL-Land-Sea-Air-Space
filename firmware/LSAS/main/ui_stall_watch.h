#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Timer-task-owned policy. Unsigned intervals tolerate the millisecond wrap.
 * Report a sustained block, then at most once per ten seconds, and recovery. */
typedef struct { bool reported; uint32_t last_report_ms; } ui_stall_watch_t;
typedef enum { UI_STALL_QUIET, UI_STALL_REPORT, UI_STALL_RECOVERED } ui_stall_event_t;
static inline ui_stall_event_t ui_stall_watch_poll(ui_stall_watch_t *state,
                                                  uint32_t now, uint32_t heartbeat)
{
    if (now - heartbeat < 5000U) {
        bool recovered = state->reported;
        state->reported = false;
        return recovered ? UI_STALL_RECOVERED : UI_STALL_QUIET;
    }
    if (!state->reported || now - state->last_report_ms >= 10000U) {
        state->reported = true;
        state->last_report_ms = now;
        return UI_STALL_REPORT;
    }
    return UI_STALL_QUIET;
}
