#pragma once
#include <stdbool.h>
#include <stdint.h>
#define AW_MAX 8
#define AW_INTERVAL_MS (1800ULL * 1000)
#define AW_PACE_MS 15000ULL
typedef struct {
  char hex[8];
  uint64_t due;
} aw_entry_t;
typedef struct {
  aw_entry_t entries[AW_MAX];
  uint64_t ready, pace;
  unsigned cursor;
} aw_schedule_t;
void aw_init(aw_schedule_t *s, uint64_t now);
void aw_sync(aw_schedule_t *s, const char hex[][9], unsigned count,
             uint64_t now);
int aw_due(const aw_schedule_t *s, uint64_t now);
void aw_complete(aw_schedule_t *s, unsigned slot, uint64_t now);
uint64_t aw_next(const aw_schedule_t *s);

/* Backend timestamp may be seconds or milliseconds. Negative means untrusted.
 */
double aw_provider_delay(int64_t receipt, double provider_time);
/* Anonymous ADSB.lol allowance; reserve scheduled observations before regional
 * polling. Other devices on the same IP remain governed by Retry-After. */
enum { AW_API_REGIONAL,AW_API_MANUAL,AW_API_WATCH };
typedef struct {int64_t bucket;uint32_t total,regional,manual;} aw_api_budget_t;
bool aw_api_take(aw_api_budget_t *,int64_t now,unsigned kind,unsigned favorites);
