#pragma once
#include "aircraft_history_store.h"
#define AY_DAYS 365
#define AY_DAILY_MAX 48
#define AY_SOURCE 3U
#define AY_INTERVAL 1800
/* UTC-calendar-day retention; same validated 152-byte observation format. */
typedef struct {
  char directory[384], hex[8];
  int64_t today;
  uint16_t counts[AY_DAYS];
  uint32_t total;
  ah_record_t last;
} ay_store_t;
ah_error_t ay_open(ay_store_t *store, const char *root, const char *hex,
                   int64_t now, bool create);
ah_error_t ay_append(ay_store_t *store, const ah_record_t *record,
                     uint64_t available_budget);
ah_error_t ay_page(const ay_store_t *store, uint32_t page,
                   ah_record_t records[AH_PAGE_SIZE], size_t *count);
uint64_t ay_usage(const char *root, int64_t now, bool prune);
