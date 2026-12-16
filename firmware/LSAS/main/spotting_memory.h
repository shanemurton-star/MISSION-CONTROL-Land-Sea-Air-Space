#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
  uint64_t low_since_ms;
  bool tracking;
} spotting_memory_guard_t;
/* Incumbent plain-TCP stream only. Admission remains 64 KiB/12 KiB contiguous.
 * Keep the 48 KiB sustained reserve, allow at most 1.5s of transient TLS
 * demand, and withdraw immediately below a 32 KiB emergency floor. */
bool spotting_memory_withdraw(spotting_memory_guard_t *, size_t free_bytes,
                              uint64_t now_ms);
