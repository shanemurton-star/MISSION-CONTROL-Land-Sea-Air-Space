#pragma once
#include "lvgl.h"
#include "sharp_map_pack.h"
typedef struct sharp_map_view sharp_map_view_t;
typedef struct {
  size_t cache_bytes, frame_bytes, peak_frame_bytes;
  unsigned reads, hits, failures, max_sd_read_ms, last_frame_ms;
} sharp_map_metrics_t;
void sharp_map_metrics(sharp_map_metrics_t *);
/* GUI-thread API. No file I/O or decoding occurs in these functions.
 * owner deletion unregisters the worker client and releases the GUI frame
 * lease. For DRAW_MAIN use a transparent sibling before native overlay
 * children; for DRAW_POST register before the existing overlay callback. Manual
 * drawing is supported for maps whose native overlays share one drawing
 * callback. */
sharp_map_view_t *sharp_map_attach(lv_obj_t *owner, sharp_map_id_t map,
                                   int width, int height,
                                   lv_event_code_t draw_event);
void sharp_map_set(sharp_map_view_t *, double x, double y, double sx,
                   double sy);
bool sharp_map_ready(const sharp_map_view_t *);
void sharp_map_fallback(sharp_map_view_t *, lv_obj_t *image);
void sharp_map_draw(sharp_map_view_t *, lv_layer_t *, const lv_area_t *);
void sharp_map_status_label(sharp_map_view_t *, lv_obj_t *label);
void sharp_map_status_prefix(sharp_map_view_t *, const char *prefix);
const char *sharp_map_status(sharp_map_view_t *);
#ifndef ESP_PLATFORM
/* Host only: real disk worker, bounded wait and fault injection. Never compiled
 * into firmware; no host server or runtime desktop dependency. */
void sharp_map_host_root(const char *root);
void sharp_map_host_stop(void);
bool sharp_map_host_wait(sharp_map_view_t *, unsigned milliseconds);
void sharp_map_host_settle(unsigned milliseconds);
void sharp_map_host_remount(void);
void sharp_map_host_fault(bool storage, bool allocation);
#endif

/* Signal Reach uses its editorial fallback until a versioned SD palette is present. */
void sharp_map_require_editorial_world(sharp_map_view_t *);

/* Maritime-only fill/transparent land; cached source tiles remain unchanged. */
void sharp_map_lake_overview_palette(sharp_map_view_t *);
