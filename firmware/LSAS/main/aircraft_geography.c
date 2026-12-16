#include "aircraft_geography.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
typedef struct { int16_t x, y; } geo_point_t;
typedef struct {
  uint32_t first;
  uint16_t count;
  int16_t west, south, east, north;
} geo_ring_t;
typedef struct { uint16_t first, count; const char *name; } geo_region_t;
#include "aircraft_geography_data.inc"
static bool contains(const geo_region_t *region, double x, double y) {
  bool inside = false;
  for (unsigned r = region->first; r < region->first + region->count; r++) {
    const geo_ring_t *ring = &geo_rings[r];
    if (x < ring->west || x > ring->east || y < ring->south || y > ring->north)
      continue;
    // Even/odd across every ring preserves holes and disconnected islands.
    const geo_point_t *points = geo_points + ring->first;
    for (unsigned i = 0, j = ring->count - 1; i < ring->count; j = i++) {
      double ax = points[i].x, ay = points[i].y;
      double bx = points[j].x, by = points[j].y;
      if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax)
        inside = !inside;
    }
  }
  return inside;
}
bool aircraft_geography_label(double lat, double lon, char *label, size_t n) {
  if (!label || !n) return false;
  label[0] = 0;
  if (!isfinite(lat) || !isfinite(lon) || fabs(lat) > 90 || fabs(lon) > 180)
    return false;
  double x = lon * 100, y = lat * 100;
  for (unsigned i = 0; i < GEO_REGION_COUNT; i++)
    if (contains(&geo_regions[i], x, y)) {
      snprintf(label, n, "%s", geo_regions[i].name);
      return true;
    }
  return false;
}
