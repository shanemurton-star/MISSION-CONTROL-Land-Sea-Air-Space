#pragma once

#include "lvgl.h"

lv_obj_t *weather_icon_create(lv_obj_t *parent, const char *condition);
void weather_icon_set_condition(lv_obj_t *image, const char *condition);
/* One mapping for editorial pages and forecasts. URI is the actual NWS icon
 * URL when reported; NULL supports migrated caches and forecast text. */
const lv_image_dsc_t *weather_condition_asset(const char *condition,
                                            const char *icon_uri);

