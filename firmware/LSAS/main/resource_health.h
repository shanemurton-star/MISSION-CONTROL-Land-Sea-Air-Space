#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
  uint64_t total, free;
  bool valid, warning;
} health_resource_t;
#define HEALTH_FREE_WARN_PERCENT 12U
#define HEALTH_FREE_RECOVER_PERCENT 16U
static inline void health_resource_warning(health_resource_t *r, bool *low) {
  r->valid = r->valid && r->total > 0 && r->free <= r->total;
  if (!r->valid)
    *low = false;
  else if ((double)r->free / r->total < HEALTH_FREE_WARN_PERCENT / 100.0)
    *low = true;
  else if ((double)r->free / r->total > HEALTH_FREE_RECOVER_PERCENT / 100.0)
    *low = false;
  r->warning = *low;
}
