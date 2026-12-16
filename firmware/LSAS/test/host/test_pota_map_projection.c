#include "pota_service.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static pota_map_result_t map_at_zoom(double latitude, double longitude, uint8_t zoom)
{
    const double pi = 3.14159265358979323846;
    const double scale = (double)(POTA_MAP_TILE_SIZE << zoom);
    double wx = (longitude + 180.0) / 360.0 * scale;
    double wy = (1.0 - asinh(tan(latitude * pi / 180.0)) / pi) * 0.5 * scale;
    return (pota_map_result_t){.tile_count = 9, .generation = 1, .ready = true, .zoom = zoom,
        .center_latitude = latitude, .center_longitude = longitude,
        .left_world_pixel = floor(wx - POTA_MAP_VIEW_WIDTH / 2.0),
        .top_world_pixel = floor(wy - POTA_MAP_VIEW_HEIGHT / 2.0), .center_world_x = wx};
}

static pota_map_result_t map_at(double latitude, double longitude)
{
    return map_at_zoom(latitude, longitude, POTA_MAP_ZOOM);
}

int main(void)
{
    pota_map_result_t home = map_at(42.79, -83.63);
    int16_t x, y;
    assert(pota_map_project(&home, 42.79, -83.63, &x, &y));
    assert(x >= 298 && x <= 299 && y >= 184 && y <= 185);
    int16_t cx = x, cy = y;
    assert(pota_map_project(&home, 43.0, -83.0, &x, &y));
    assert(x > cx && y < cy); /* East is right, north is up. */
    assert(pota_map_project(&home, 42.5, -84.0, &x, &y));
    assert(x < cx && y > cy);
    assert(!pota_map_project(&home, 0.0, 0.0, &x, &y));
    assert(!pota_map_project(&home, NAN, -83.63, &x, &y));
    assert(!pota_map_project(&home, 91.0, 0.0, &x, &y));
    assert(!pota_map_project(&home, 0.0, INFINITY, &x, &y));
    assert(!pota_map_project(&home, 0.0, 181.0, &x, &y));
    assert(!pota_map_project(NULL, 0.0, 0.0, &x, &y));
    assert(!pota_map_project(&home, 42.79, -83.63, NULL, &y));
    pota_map_result_t empty = {0};
    assert(!pota_map_project(&empty, 0.0, 0.0, &x, &y));
    pota_map_result_t seam = map_at(0.0, 179.9);
    assert(pota_map_project(&seam, 0.0, -179.9, &x, &y));
    assert(x >= 307 && x <= 308); /* Short path across the antimeridian. */
    pota_map_result_t other = map_at(-33.86, 151.21);
    other.generation = 2;
    assert(pota_map_project(&other, -33.86, 151.21, &x, &y));
    assert(!pota_map_project(&other, 42.79, -83.63, &x, &y));
    assert(pota_map_project(&home, 42.79, -83.63, &x, &y)); /* Old frame stays coherent. */
    assert(x == cx && y == cy);
    pota_map_result_t closer = map_at_zoom(42.79, -83.63, 7);
    assert(pota_map_matches(&closer, 42.79, -83.63, 7));
    assert(!pota_map_matches(&closer, 42.79, -83.63, 6));
    assert(!pota_map_matches(&closer, 42.80, -83.63, 7));
    assert(!pota_map_matches(&closer, NAN, -83.63, 7));
    assert(!pota_map_matches(NULL, 42.79, -83.63, 7));
    seam.center_longitude = 180;
    assert(pota_map_matches(&seam, 0, -180, POTA_MAP_ZOOM));
    assert(pota_map_project(&closer, 42.79, -83.63, &x, &y));
    assert(abs(x - cx) <= 1 && abs(y - cy) <= 1);
    assert(pota_map_project(&home, 42.79, -83.0, &x, &y));
    int offset = x - cx;
    assert(pota_map_project(&closer, 42.79, -83.0, &x, &y));
    assert(abs((x - cx) - 2 * offset) <= 1);
    assert(pota_map_zoom_for_radius(42.79, 160) == 7);
    assert(pota_map_zoom_for_radius(42.79, 10) == 10);
    assert(pota_map_zoom_for_radius(42.79, 1000) == 4);
    assert(pota_map_zoom_for_radius(80, 160) < pota_map_zoom_for_radius(42.79, 160));
    assert(pota_map_zoom_for_radius(NAN, 160) == POTA_MAP_ZOOM);
    assert(pota_map_zoom_for_radius(42.79, 0) == POTA_MAP_ZOOM);
    closer.zoom = 0;
    assert(!pota_map_project(&closer, 42.79, -83.63, &x, &y));
    home.left_world_pixel = NAN;
    assert(!pota_map_project(&home, 42.79, -83.63, &x, &y));
    puts("POTA map projection tests passed: orientation, bounds, dateline, independent zoom frames, radius fit, invalid data.");
    return 0;
}
