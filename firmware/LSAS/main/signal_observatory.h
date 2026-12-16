#pragma once
#include "lvgl.h"
#include "radio_spots_service.h"
#include "reach_viewport.h"
#include "sharp_map.h"

enum { SIGNAL_OBSERVATORY_ROWS = 12, SIGNAL_OBSERVATORY_BANDS = 11, SIGNAL_MAP_WIDTH=634, SIGNAL_MAP_HEIGHT=336 };
typedef struct {
  lv_obj_t *box, *name, *country, *detail, *distance, *snr, *dot;
} signal_observatory_row_t;
typedef struct {
  lv_obj_t *source, *receivers, *reports, *refresh, *empty, *list_message,
      *list_scroll, *map_overlay, *map_image, *farthest, *updated, *scope, *wifi, *source_lamp, *call_label, *title, *farthest_unit, *farthest_group;
  char callsign[20];
  lv_obj_t *bars[11], *band_counts[11], *regions[6];
  lv_obj_t *menu, *settings, *station;
  lv_obj_t *map_clip, *zoom_in, *zoom_out, *zoom_label, *world_reset;
  sharp_map_view_t *sharp;
  reach_viewport_t viewport;
  reach_canvas_t canvas;
  unsigned fallback_width,fallback_height;
  lv_point_t drag_last;
  bool dragging;
  signal_observatory_row_t rows[SIGNAL_OBSERVATORY_ROWS];
  const signal_reach_snapshot_t
      *snapshot; /* Read-only UI-owned snapshot; no service access. */
} signal_observatory_t;

uint32_t signal_observatory_band_color(unsigned band);
void signal_observatory_create(signal_observatory_t *view, const char *callsign,
                               bool configured, const lv_image_dsc_t *map,
                               const signal_reach_snapshot_t *snapshot,
                               lv_event_cb_t menu, lv_event_cb_t settings,
                               lv_event_cb_t station);
void signal_observatory_histogram(signal_observatory_t *view,
                                  const unsigned counts[11], unsigned peak,
                                  unsigned reports);
void signal_observatory_row(signal_observatory_t *view, unsigned row,
                            const char *name, const char *country,
                            const char *band, const char *mode, float miles,
                            int snr, unsigned band_index);
void signal_observatory_freshness(signal_observatory_t *,radio_spots_status_t,bool,int64_t,int64_t,int64_t,bool);

void signal_observatory_identity(signal_observatory_t *,const char *);

void signal_observatory_farthest(signal_observatory_t *,float);
