#include "aircraft_watch_model.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
void aw_init(aw_schedule_t *s, uint64_t now) {
  memset(s, 0, sizeof(*s));
  s->ready = now + 120000;
  s->pace = s->ready;
}
static bool normalize(char out[8], const char in[9]) {
  if (!memchr(in, 0, 9) || strlen(in) != 6)
    return false;
  for (unsigned i = 0; i < 6; i++) {
    if (!isxdigit((unsigned char)in[i]))
      return false;
    out[i] = toupper((unsigned char)in[i]);
  }
  out[6] = out[7] = 0;
  return true;
}
void aw_sync(aw_schedule_t *s, const char hex[][9], unsigned count,
             uint64_t now) {
  aw_entry_t next[AW_MAX] = {0};
  unsigned n = 0;
  for (unsigned i = 0; i < count && i < AW_MAX; i++) {
    char h[8];
    if (!normalize(h, hex[i]))
      continue;
    bool duplicate = false;
    for (unsigned j = 0; j < n; j++)
      if (!strcmp(h, next[j].hex))
        duplicate = true;
    if (duplicate)
      continue;
    memcpy(next[n].hex, h, 8);
    next[n].due = now;
    for (unsigned j = 0; j < AW_MAX; j++)
      if (!strcmp(s->entries[j].hex, h)) {
        next[n].due = s->entries[j].due;
        break;
      }
    n++;
  }
  memcpy(s->entries, next, sizeof(next));
}
int aw_due(const aw_schedule_t *s, uint64_t now) {
  if (now < s->ready || now < s->pace)
    return -1;
  for (unsigned n = 0; n < AW_MAX; n++) {
    unsigned i = (s->cursor + n) % AW_MAX;
    if (s->entries[i].hex[0] && now >= s->entries[i].due)
      return i;
  }
  return -1;
}
void aw_complete(aw_schedule_t *s, unsigned slot, uint64_t now) {
  if (slot >= AW_MAX || !s->entries[slot].hex[0])
    return;
  s->entries[slot].due = now + AW_INTERVAL_MS;
  s->pace = now + AW_PACE_MS;
  s->cursor = (slot + 1) % AW_MAX;
}
uint64_t aw_next(const aw_schedule_t *s) {
  uint64_t next = UINT64_MAX;
  for (unsigned i = 0; i < AW_MAX; i++)
    if (s->entries[i].hex[0] && s->entries[i].due < next)
      next = s->entries[i].due;
  if (next == UINT64_MAX)
    return 0;
  if (next < s->ready)
    next = s->ready;
  if (next < s->pace)
    next = s->pace;
  return next;
}

double aw_provider_delay(int64_t receipt, double stamp) {
  if (!isfinite(stamp) || receipt < 1704067200)
    return -1;
  if (stamp > 100000000000.)
    stamp /= 1000.;
  double delay = receipt - stamp;
  if (stamp < 1704067200 || delay > 300 || delay < -60)
    return -1;
  return delay > 0 ? delay : 0;
}
bool aw_api_take(aw_api_budget_t *b,int64_t now,unsigned kind,unsigned favorites) {
 if(!b||now<1704067200||kind>AW_API_WATCH)return false;
 int64_t bucket=now/86400;
 if(b->bucket>bucket)return false;
 if(b->bucket!=bucket){memset(b,0,sizeof(*b));b->bucket=bucket;}
 unsigned reserved=(favorites>AW_MAX?AW_MAX:favorites)*48;
 unsigned interactive=500-reserved;
 if(b->total>=500)return false;
 if(kind!=AW_API_WATCH&&b->regional+b->manual>=interactive)return false;
 if(kind==AW_API_REGIONAL&&b->regional>=interactive-16)return false;
 b->total++;if(kind==AW_API_REGIONAL)b->regional++;if(kind==AW_API_MANUAL)b->manual++;
 return true;
}
