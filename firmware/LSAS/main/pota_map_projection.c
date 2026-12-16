#include "pota_service.h"
#include <math.h>

bool pota_map_matches(const pota_map_result_t *map, double latitude, double longitude, uint8_t zoom)
{
    return map && zoom >= POTA_MAP_MIN_ZOOM && zoom <= POTA_MAP_MAX_ZOOM &&
        map->zoom == zoom && isfinite(latitude) && fabs(latitude) <= 90 &&
        isfinite(longitude) && fabs(longitude) <= 180 &&
        fabs(map->center_latitude - latitude) < 0.001 &&
        fabs(remainder(map->center_longitude - longitude, 360.0)) < 0.001;
}

uint8_t pota_map_zoom_for_radius(double latitude, double radius_km)
{
    if (!isfinite(latitude) || fabs(latitude) > 90 || !isfinite(radius_km) || radius_km <= 0)
        return POTA_MAP_ZOOM;
    latitude = fmax(-85.05112878, fmin(85.05112878, latitude));
    const double circumference_km = 40030.173592;
    double diameter = radius_km * 2;
    for (int zoom = POTA_MAP_MAX_ZOOM; zoom >= (int)POTA_MAP_MIN_ZOOM; --zoom) {
        double km_per_pixel = circumference_km * cos(latitude * 3.14159265358979323846 / 180) /
                              (double)(POTA_MAP_TILE_SIZE << zoom);
        if (diameter <= (POTA_MAP_VIEW_HEIGHT - 4) * km_per_pixel) return (uint8_t)zoom;
    }
    return POTA_MAP_MIN_ZOOM;
}

bool pota_map_project(const pota_map_result_t *map, double latitude, double longitude,
                       int16_t *x, int16_t *y)
{
    if (!map || !x || !y || !map->tile_count ||
        map->zoom < POTA_MAP_MIN_ZOOM || map->zoom > POTA_MAP_MAX_ZOOM ||
        !isfinite(latitude) || !isfinite(longitude) ||
        latitude < -90.0 || latitude > 90.0 || longitude < -180.0 || longitude > 180.0 ||
        !isfinite(map->left_world_pixel) || !isfinite(map->top_world_pixel) ||
        !isfinite(map->center_world_x)) return false;
    const double pi = 3.14159265358979323846;
    const double scale = (double)(POTA_MAP_TILE_SIZE << map->zoom);
    double world_x = (longitude + 180.0) / 360.0 * scale;
    /* Use the copy of the geometry supplied with the rendered tiles. */
    world_x = map->center_world_x + remainder(world_x - map->center_world_x, scale);
    latitude = fmax(-85.05112878, fmin(85.05112878, latitude));
    double world_y = (1.0 - asinh(tan(latitude * pi / 180.0)) / pi) * 0.5 * scale;
    double px = round(world_x - map->left_world_pixel);
    double py = round(world_y - map->top_world_pixel);
    if (px < 0 || px >= POTA_MAP_VIEW_WIDTH || py < 0 || py >= POTA_MAP_VIEW_HEIGHT)
        return false;
    *x = (int16_t)px;
    *y = (int16_t)py;
    return true;
}
