#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    UI_PAGE_OTHER, UI_PAGE_SPLASH, UI_PAGE_HOME, UI_PAGE_HAM, UI_PAGE_WEATHER,
    UI_PAGE_APRS, UI_PAGE_POTA, UI_PAGE_AIRCRAFT, UI_PAGE_SATELLITES,
    UI_PAGE_SOLAR, UI_PAGE_SIGNAL_REACH, UI_PAGE_LOGBOOK, UI_PAGE_CONTACT,
    UI_PAGE_MARITIME, UI_PAGE_LIVE_SPOTS, UI_PAGE_MY_POTA, UI_PAGE_RESERVED_16, UI_PAGE_COUNT
} ui_page_t;
typedef enum { UI_RENDER_STEADY, UI_RENDER_FIRST_FRAME, UI_RENDER_MAP_INSTALL } ui_render_phase_t;
typedef struct {
    uint32_t elapsed_ms;
    int64_t at_us;
    ui_page_t page;
    ui_render_phase_t phase;
} ui_render_peak_t;

static inline bool ui_render_record_peak(ui_render_peak_t *peak, uint32_t elapsed_ms,
                                        int64_t at_us, ui_page_t page, ui_render_phase_t phase)
{
    if (!peak || at_us < 0 || (unsigned)page >= UI_PAGE_COUNT ||
        (unsigned)phase > UI_RENDER_MAP_INSTALL || elapsed_ms <= peak->elapsed_ms) return false;
    *peak = (ui_render_peak_t){elapsed_ms, at_us, page, phase};
    return true;
}
