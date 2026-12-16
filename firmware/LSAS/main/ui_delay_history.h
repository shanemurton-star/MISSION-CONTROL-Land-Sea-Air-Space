#pragma once
#include <stdint.h>
#define UI_DELAY_MISSING UINT32_MAX
/* Missing heartbeat intervals are gaps, never fabricated repeated values. */
typedef struct {
  uint32_t value[60], peak;
  unsigned head, count;
  int64_t at;
} ui_delay_history_t;
static inline void ui_delay_history_add(ui_delay_history_t *h, int64_t now,
                                        uint32_t delay) {
  if (delay > h->peak)
    h->peak = delay;
  if (!h->at) {
    h->at = now;
    return;
  }
  int64_t intervals = (now - h->at) / 2000000;
  if (intervals < 1)
    return;
  unsigned slots = intervals > 60 ? 60 : (unsigned)intervals;
  for (unsigned i = 0; i < slots; i++) {
    h->value[h->head] = i == slots - 1 ? h->peak : UI_DELAY_MISSING;
    h->head = (h->head + 1) % 60;
    if (h->count < 60)
      h->count++;
  }
  h->at += intervals * 2000000;
  h->peak = 0;
}
static inline void ui_delay_history_copy(const ui_delay_history_t *h,
                                         uint32_t out[60], unsigned *count) {
  *count = h->count;
  for (unsigned i = 0; i < h->count; i++)
    out[i] = h->value[(h->head + 60 - h->count + i) % 60];
}
