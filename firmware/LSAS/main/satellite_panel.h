#pragma once
#include "lvgl.h"
#include "satellite_colors.h"
#include "satellite_service.h"
typedef struct {
    satellite_colors_t colors;
    lv_obj_t *source, *sky, *count, *empty, *list, *age, *status_lamp;
    lv_obj_t *markers[SATELLITE_COUNT], *labels[SATELLITE_COUNT], *pointing[SATELLITE_COUNT],
        *dots[SATELLITE_COUNT], *leaders[SATELLITE_COUNT];
    lv_point_precise_t leader_points[SATELLITE_COUNT][2];
    lv_obj_t *rows[SATELLITE_COUNT], *names[SATELLITE_COUNT], *badges[SATELLITE_COUNT],
        *details[SATELLITE_COUNT];
} satellite_panel_t;
void satellite_panel_create(satellite_panel_t *p, lv_event_cb_t menu, lv_event_cb_t settings,
                            lv_event_cb_t dossier);
bool satellite_panel_project(lv_obj_t *sky, float azimuth, float elevation, int *x, int *y);
void satellite_panel_marker(satellite_panel_t *p, unsigned i, const satellite_record_t *sat);
void satellite_panel_row(satellite_panel_t *p, unsigned row, const satellite_record_t *sat,
                         bool active, bool next, const char *local_time);
void satellite_panel_unavailable(satellite_panel_t *p);

void satellite_panel_sync_colors(satellite_panel_t *p, const satellite_snapshot_t *snapshot);

void satellite_panel_source(satellite_panel_t *, const char *, uint32_t);
