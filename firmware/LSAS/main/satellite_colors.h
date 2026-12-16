#pragma once
#include <stddef.h>
#include <stdint.h>
#define SAT_COLOR_CAPACITY 8
/* Session palette: identity survives sorting; a set pass releases its slot. */
typedef struct {
  uint32_t catalog[SAT_COLOR_CAPACITY];
} satellite_colors_t;
void satellite_colors_sync(satellite_colors_t *s, const uint32_t *active,
                           size_t n);
uint32_t satellite_colors_get(const satellite_colors_t *s, uint32_t catalog);
