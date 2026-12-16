#include "ui_render_profile.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    ui_render_peak_t peak = {0};
    assert(ui_render_record_peak(&peak, 350, 1000000, UI_PAGE_APRS, UI_RENDER_MAP_INSTALL));
    assert(peak.page == UI_PAGE_APRS && peak.phase == UI_RENDER_MAP_INSTALL && peak.at_us == 1000000);
    assert(!ui_render_record_peak(&peak, 100, 2000000, UI_PAGE_HOME, UI_RENDER_FIRST_FRAME));
    assert(!ui_render_record_peak(&peak, 350, 3000000, UI_PAGE_WEATHER, UI_RENDER_STEADY));
    assert(peak.at_us == 1000000);
    assert(ui_render_record_peak(&peak, 600, 4000000, UI_PAGE_HOME, UI_RENDER_FIRST_FRAME));
    assert(peak.page == UI_PAGE_HOME && peak.elapsed_ms == 600);
    assert(!ui_render_record_peak(&peak, 700, -1, UI_PAGE_HAM, UI_RENDER_STEADY));
    assert(!ui_render_record_peak(&peak, 700, 1, UI_PAGE_COUNT, UI_RENDER_STEADY));
    assert(!ui_render_record_peak(&peak, 700, 1, UI_PAGE_HAM, (ui_render_phase_t)-1));
    assert(!ui_render_record_peak(NULL, 700, 1, UI_PAGE_HAM, UI_RENDER_STEADY));
    peak = (ui_render_peak_t){0};
    assert(ui_render_record_peak(&peak, 10, 5000000, UI_PAGE_SPLASH, UI_RENDER_STEADY));
    assert(peak.elapsed_ms == 10 && peak.page == UI_PAGE_SPLASH);
    assert(ui_render_record_peak(&peak,11,6000000,UI_PAGE_RESERVED_16,UI_RENDER_FIRST_FRAME));
    assert(peak.page==UI_PAGE_RESERVED_16 && peak.phase==UI_RENDER_FIRST_FRAME);
    puts("UI render profile tests passed: peak attribution, ties, windows and invalid inputs.");
    return 0;
}
