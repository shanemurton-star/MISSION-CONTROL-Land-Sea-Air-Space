#pragma once
#include "waterway_geography.h"
#include <stdbool.h>
#define WATERWAY_ASSET_MAX_SEGMENTS 2048U
/* Disk format is explicitly little endian: magic/version/region/source/count/
 * FNV1a(payload), followed by count int16 x1/y1/x2/y2 normalized segments.
 * Region fixes the projection/bounds; source 1=OSM (ODbL), 2=NOAA. */
bool waterway_asset_valid(const uint8_t *bytes, size_t size, unsigned region);
const waterway_geography_t *waterway_asset_get(unsigned region);
const char *waterway_asset_source(unsigned region);
void waterway_assets_start(void);
