#pragma once
#include "aprs_types.h"
#include "lvgl.h"
#include "pota_service.h"
/* Copies presentation state; retains only the immutable displayed tile lease.
 */
lv_obj_t *aprs_dossier_open(const aprs_station_t *, const pota_map_result_t *,
                            pota_map_lease_t *, const aprs_track_t *,
                            lv_event_cb_t, lv_event_cb_t, lv_event_cb_t,
                            lv_event_cb_t, lv_obj_t **);
