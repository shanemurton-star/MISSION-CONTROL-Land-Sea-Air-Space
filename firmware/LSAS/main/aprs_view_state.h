#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool visible;
    int16_t x, y;
    uint32_t color, border_color;
    uint8_t border_width;
    int type;
} aprs_marker_view_t;

enum {
    APRS_VIEW_VISIBILITY = 1U,
    APRS_VIEW_POSITION = 2U,
    APRS_VIEW_APPEARANCE = 4U,
    APRS_VIEW_GLYPH = 8U,
};

/* Compare rendered pixels, not packet identity: rebinding a same-looking
 * marker still uses the separately held UI snapshot for selection. */
static inline unsigned aprs_marker_changes(const aprs_marker_view_t *old,
                                           const aprs_marker_view_t *next)
{
    unsigned changes = old->visible != next->visible ? APRS_VIEW_VISIBILITY : 0;
    if (!next->visible) return changes;
    if (!old->visible || old->x != next->x || old->y != next->y)
        changes |= APRS_VIEW_POSITION;
    if (!old->visible || old->color != next->color ||
        old->border_color != next->border_color || old->border_width != next->border_width)
        changes |= APRS_VIEW_APPEARANCE;
    if (!old->visible || old->type != next->type) changes |= APRS_VIEW_GLYPH;
    return changes;
}
