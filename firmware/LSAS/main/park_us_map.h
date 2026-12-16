#pragma once
#include "lvgl.h"
#include <stdbool.h>
bool park_us_contains(double latitude, double longitude);
void park_us_map(lv_obj_t *parent, int width, int height);
void park_us_project(double latitude, double longitude, int width, int height, int *x, int *y);
