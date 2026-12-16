#include "aprs_view_state.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    aprs_marker_view_t old = {0};
    aprs_marker_view_t next = {.visible = true, .x = 20, .y = 30,
        .color = 0x39D98A, .border_color = 0xFFCF5A, .type = 1};
    assert(aprs_marker_changes(&old, &old) == 0);
    assert(aprs_marker_changes(&old, &next) == 15);
    old = next;
    assert(aprs_marker_changes(&old, &next) == 0);
    next.x++;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_POSITION);
    next = old; next.y--;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_POSITION);
    next = old; next.border_width = 2;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_APPEARANCE);
    next = old; next.border_color++;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_APPEARANCE);
    next = old; next.color++;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_APPEARANCE);
    next = old; next.type++;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_GLYPH);
    next.visible = false;
    assert(aprs_marker_changes(&old, &next) == APRS_VIEW_VISIBILITY);
    old = next; next.x++; next.color++;
    assert(aprs_marker_changes(&old, &next) == 0);
    next.visible = true;
    assert(aprs_marker_changes(&old, &next) == 15);
    puts("APRS view state tests passed: unchanged, movement, style, glyph, hide/show.");
}
