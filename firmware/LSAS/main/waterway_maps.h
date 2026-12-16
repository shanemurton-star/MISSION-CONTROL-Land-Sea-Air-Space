#pragma once
#include "lvgl.h"
#include "sharp_map_pack.h"
typedef struct {
  const char *text;
  double lat, lon;
  int dx, dy, width, min_zoom;
  bool leader;
} waterway_map_label_t;
typedef struct {
  const char *title, *subtitle, *map_title;
  /* FULL regional pixel-area bounds. All sharp levels use this extent. */
  double west, south, east, north;
  const lv_image_dsc_t *image, *focus_image;
  /* Optional CURATED FOCUS fallback crop: never a full-region tile extent. */
  double focus_west, focus_south, focus_east, focus_north;
  const waterway_map_label_t *labels;
  unsigned label_count;
  int initial_zoom;
  double focus_lat, focus_lon;
  sharp_map_id_t full_extent_map;
} waterway_map_t;
extern const waterway_map_t waterway_maps[5];
