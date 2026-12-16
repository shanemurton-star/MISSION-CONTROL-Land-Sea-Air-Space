#pragma once
#include "aircraft_service.h"
#include "lvgl.h"
typedef struct {
    double latitude, longitude, cos_lat, nm_per_pixel;
    unsigned count;
    lv_point_t xy[AIRCRAFT_TRACK_POINTS];
    bool inside[AIRCRAFT_TRACK_POINTS], join[AIRCRAFT_TRACK_POINTS];
} aircraft_track_geometry_t;
void aircraft_track_geometry(const aircraft_track_point_t *, size_t, unsigned range_nm,
                             aircraft_track_geometry_t *);
void aircraft_track_panel_create(const aircraft_target_t *, const aircraft_track_point_t *, size_t,
                                 double home_lat, double home_lon, lv_event_cb_t menu,
                                 lv_event_cb_t settings, lv_event_cb_t close,
                                 lv_event_cb_t profile);
void aircraft_track_panel_update(const aircraft_target_t *, const aircraft_track_point_t *, size_t);

bool aircraft_track_panel_target(aircraft_target_t *);
