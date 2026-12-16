#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {
  const char *name;
  double south, north, west, east;
  const int16_t (*segments)[4];
  size_t count;
} waterway_geography_t;
extern const waterway_geography_t waterway_geography[5];
