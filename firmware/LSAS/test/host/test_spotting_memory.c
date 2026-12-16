#include "spotting_memory.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
  spotting_memory_guard_t g = {0};
  assert(!spotting_memory_withdraw(&g, 70 * 1024, 0));
  assert(!spotting_memory_withdraw(&g, 37 * 1024, 100));
  assert(!spotting_memory_withdraw(&g, 37 * 1024, 900));
  assert(!spotting_memory_withdraw(&g, 60 * 1024, 1000) && !g.tracking);
  assert(!spotting_memory_withdraw(&g, 40 * 1024, 2000));
  assert(!spotting_memory_withdraw(&g, 40 * 1024, 3499));
  assert(spotting_memory_withdraw(&g, 40 * 1024, 3500));
  g = (spotting_memory_guard_t){0};
  assert(spotting_memory_withdraw(&g, 31 * 1024, 1));
  g = (spotting_memory_guard_t){0};
  assert(!spotting_memory_withdraw(&g, 32 * 1024, 0));
  assert(!spotting_memory_withdraw(&g, 32 * 1024, 1499));
  assert(spotting_memory_withdraw(&g, 32 * 1024, 1500));
  assert(!spotting_memory_withdraw(&g, 48 * 1024, 1501));
  assert(!spotting_memory_withdraw(&g, 40 * 1024, 9000));
  assert(!spotting_memory_withdraw(&g, 40 * 1024, 8000));
  assert(!spotting_memory_withdraw(&g, 40 * 1024, 9499));
  assert(spotting_memory_withdraw(&g, 40 * 1024, 9500));
  puts("Cluster memory guard PASS: short measured TLS dip/recovery, sustained "
       "48KiB reserve, immediate 32KiB floor, exact bounds, zero uptime and "
       "backward time.");
}
