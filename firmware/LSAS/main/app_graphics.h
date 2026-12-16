#pragma once
#include "ui_theme.h"
#include "vessel_art.h"
/* Shared registry owns canvas, anchor and semantic label; consumers never infer
 * a particular ship or subtype from this illustrative asset. */
typedef struct {
  const lv_image_dsc_t *image;
  int width, height;
  const char *caption;
  uint32_t decoded_limit;
} app_graphic_t;
app_graphic_t app_graphic_vessel(vessel_art_class_t family);
lv_obj_t *app_graphic_place(lv_obj_t *parent, const app_graphic_t *art, int x,
                            int y, int width, int height);
