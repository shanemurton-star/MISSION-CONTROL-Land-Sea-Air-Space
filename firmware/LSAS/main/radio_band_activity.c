#include "radio_band_activity.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void radio_band_activity_add(radio_spots_snapshot_t *snapshot,
                             const radio_spot_t *spot, int band_index)
{
    if (!snapshot || !spot || band_index < 0 || band_index >= 11 ||
        !spot->mode_bit || (spot->mode_bit & (spot->mode_bit - 1))) return;
    unsigned mode = (unsigned)__builtin_ctz(spot->mode_bit);
    radio_band_activity_t *cell = &snapshot->activity[band_index][mode];
    if (cell->reports < UINT16_MAX) cell->reports++;
    if (spot->sender_grid[0] && spot->sender[0] && isfinite(spot->distance_miles) &&
        spot->distance_miles > cell->farthest_miles) {
        cell->farthest_miles = spot->distance_miles;
        snprintf(cell->farthest_call, sizeof(cell->farthest_call), "%.19s", spot->sender);
    }
}

void radio_band_activity_select(const radio_spots_snapshot_t *snapshot,
                                unsigned band_index, uint8_t modes,
                                radio_band_activity_t *result)
{
    if (!result) return;
    memset(result, 0, sizeof(*result));
    if (!snapshot || band_index >= 11) return;
    unsigned reports = 0;
    for (unsigned mode = 0; mode < RADIO_MODE_COUNT; ++mode) {
        if (!(modes & (1U << mode))) continue;
        const radio_band_activity_t *cell = &snapshot->activity[band_index][mode];
        reports += cell->reports;
        if (cell->farthest_miles > result->farthest_miles) {
            result->farthest_miles = cell->farthest_miles;
            snprintf(result->farthest_call, sizeof(result->farthest_call), "%.19s", cell->farthest_call);
        }
    }
    result->reports = reports > UINT16_MAX ? UINT16_MAX : (uint16_t)reports;
}
