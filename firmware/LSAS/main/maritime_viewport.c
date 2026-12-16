#include "maritime_viewport.h"
#include "great_lakes_projection.h"
#include <math.h>
void maritime_viewport_init(maritime_viewport_t *v, int w, int h) {
  *v = (maritime_viewport_t){
      .width = w,
      .height = h,
      .zoom = 1,
      .scale256 = (int)floor(fmin(w / 564.0, h / 264.0) * 128) * 2};
}
void maritime_viewport_pan(maritime_viewport_t *v, double dx, double dy) {
  double s = v->scale256 * v->zoom / 256.0;
  double x = fmax(0, (564 * s - v->width) / 2),
         y = fmax(0, (264 * s - v->height) / 2);
  v->pan_x = fmax(-x, fmin(x, v->pan_x + dx));
  v->pan_y = fmax(-y, fmin(y, v->pan_y + dy));
}
void maritime_viewport_zoom(maritime_viewport_t *v, int z) {
  if (z != 1 && z != 2 && z != 4)
    return;
  double k = (double)z / v->zoom;
  v->pan_x *= k;
  v->pan_y *= k;
  v->zoom = z;
  maritime_viewport_pan(v, 0, 0);
}
void maritime_viewport_image(const maritime_viewport_t *v, int *x, int *y,
                             int *scale) {
  *scale = v->scale256 * v->zoom;
  *x = lround(v->width / 2.0 - 282 * (*scale) / 256.0 + v->pan_x);
  *y = lround(v->height / 2.0 - 132 * (*scale) / 256.0 + v->pan_y);
}
bool maritime_viewport_project(const maritime_viewport_t *v, double lat,
                               double lon, int *x, int *y) {
  if (!v || !x || !y || !isfinite(lat) || !isfinite(lon) ||
      fabs(lat) > 85.051129 || fabs(lon) > 180)
    return false;
  int ix, iy, s;
  maritime_viewport_image(v, &ix, &iy, &s);
  double north = log(tan(3.141592653589793 / 4 +
                         GREAT_LAKES_NORTH * 3.141592653589793 / 360)),
         south = log(tan(3.141592653589793 / 4 +
                         GREAT_LAKES_SOUTH * 3.141592653589793 / 360)),
         at = log(tan(3.141592653589793 / 4 + lat * 3.141592653589793 / 360));
  *x = lround(ix + (lon - GREAT_LAKES_WEST) /
                       (GREAT_LAKES_EAST - GREAT_LAKES_WEST) * 564 * s / 256.0);
  *y = lround(iy + (north - at) / (north - south) * 264 * s / 256.0);
  return *x >= 0 && *y >= 0 && *x < v->width && *y < v->height;
}
size_t maritime_viewport_hits(const int *x, const int *y, const uint32_t *id,
                              size_t n, int tx, int ty, size_t *out,
                              size_t cap) {
  size_t count = 0;
  int best = 197;
  for (size_t i = 0; i < n; i++) {
    int d = (x[i] - tx) * (x[i] - tx) + (y[i] - ty) * (y[i] - ty);
    if (x[i] >= 0 && d < best)
      best = d;
  }
  if (best > 196)
    return 0;
  for (size_t i = 0; i < n && count < cap; i++) {
    int d = (x[i] - tx) * (x[i] - tx) + (y[i] - ty) * (y[i] - ty);
    if (x[i] >= 0 && d <= 196 && sqrt((double)d) <= sqrt((double)best) + 6) {
      size_t p = count;
      while (p > 0) {
        size_t j = out[p - 1];
        int q = (x[j] - tx) * (x[j] - tx) + (y[j] - ty) * (y[j] - ty);
        if (q < d || (q == d && id[j] <= id[i]))
          break;
        out[p] = out[p - 1];
        p--;
      }
      out[p] = i;
      count++;
    }
  }
  return count;
}
