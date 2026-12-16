#include "spotting_memory.h"
bool spotting_memory_withdraw(spotting_memory_guard_t *g, size_t free_bytes,
                              uint64_t now) {
  if (free_bytes >= 48U * 1024U) {
    g->tracking = false;
    return false;
  }
  if (free_bytes < 32U * 1024U)
    return true;
  if (!g->tracking || now < g->low_since_ms) {
    g->tracking = true;
    g->low_since_ms = now;
    return false;
  }
  return now - g->low_since_ms >= 1500;
}
