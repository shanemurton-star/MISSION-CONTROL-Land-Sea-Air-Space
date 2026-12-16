#pragma once

#include "radio_spots_service.h"

/* Aggregated across the whole returned feed, not only its 40 detail records. */
void radio_band_activity_add(radio_spots_snapshot_t *snapshot,
                             const radio_spot_t *spot, int band_index);
void radio_band_activity_select(const radio_spots_snapshot_t *snapshot,
                                unsigned band_index, uint8_t modes,
                                radio_band_activity_t *result);
