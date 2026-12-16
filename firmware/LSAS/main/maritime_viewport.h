#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Canonical Mercator registration: 564x264 logical / 1128x528 image. */
typedef struct {
  int width, height, scale256, zoom;
  double pan_x, pan_y;
} maritime_viewport_t;
void maritime_viewport_init(maritime_viewport_t *v, int w, int h);
void maritime_viewport_zoom(maritime_viewport_t *v, int zoom);
void maritime_viewport_pan(maritime_viewport_t *v, double dx, double dy);
void maritime_viewport_image(const maritime_viewport_t *v, int *x, int *y,
                             int *scale256);
bool maritime_viewport_project(const maritime_viewport_t *v, double latitude,
                               double longitude, int *x, int *y);
size_t maritime_viewport_hits(const int *x, const int *y, const uint32_t *ids,
                              size_t n, int tap_x, int tap_y, size_t *out,
                              size_t capacity);
