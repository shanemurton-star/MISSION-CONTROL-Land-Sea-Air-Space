#include "spotting_codec.h"
#include <math.h>
#include <string.h>
typedef struct {
  uint8_t *p;
  size_t n, at;
  bool bad;
} io_t;
static void put(io_t *w, uint64_t v, unsigned n) {
  if (w->at + n > w->n) {
    w->bad = true;
    return;
  }
  for (unsigned i = 0; i < n; i++)
    w->p[w->at++] = v >> (8 * i);
}
static uint64_t get(io_t *r, unsigned n) {
  uint64_t v = 0;
  if (r->at + n > r->n) {
    r->bad = true;
    return 0;
  }
  for (unsigned i = 0; i < n; i++)
    v |= (uint64_t)r->p[r->at++] << (8 * i);
  return v;
}
static bool boolean_get(io_t *r) {
  unsigned v = get(r, 1);
  if (v > 1)
    r->bad = true;
  return v == 1;
}
static void text_put(io_t *w, const char *s, unsigned n) {
  bool ended = false;
  for (unsigned i = 0; i < n; i++) {
    uint8_t c = ended ? 0 : (uint8_t)s[i];
    if (!c)
      ended = true;
    put(w, c, 1);
  }
}
static void text_get(io_t *r, char *s, unsigned n) {
  for (unsigned i = 0; i < n; i++)
    s[i] = get(r, 1);
  if (!memchr(s, 0, n))
    r->bad = true;
}
static uint32_t crc(const uint8_t *p, size_t n) {
  uint32_t c = ~0U;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (unsigned b = 0; b < 8; b++)
      c = (c >> 1) ^ ((0U - (c & 1U)) & 0xedb88320U);
  }
  return ~c;
}
static void header(io_t *w, uint32_t magic, uint32_t generation,
                   unsigned count) {
  put(w, magic, 4);
  put(w, 1, 2);
  put(w, count, 2);
  put(w, generation, 4);
}
static bool check(const uint8_t *p, size_t n, uint32_t magic) {
  if (n < 16)
    return false;
  io_t r = {(uint8_t *)p, n, 0, false};
  if (get(&r, 4) != magic || get(&r, 2) != 1)
    return false;
  io_t tail = {(uint8_t *)p, n, n - 4, false};
  return get(&tail, 4) == crc(p, n - 4);
}
static size_t seal(io_t *w) {
  if (w->bad || w->at + 4 > w->n)
    return 0;
  put(w, crc(w->p, w->at), 4);
  return w->bad ? 0 : w->at;
}
size_t sp_rules_encode(uint8_t *p, size_t n, const sp_config_t *c,
                       const sp_model_t *s, uint32_t generation) {
  if (!p || !c || !s || s->watch_count > 64)
    return 0;
  io_t w = {p, n, 0, false};
  header(&w, 0x53505731, generation, s->watch_count);
  put(&w, c->cluster_enabled, 1);
  put(&w, c->psk_enabled, 1);
  put(&w, c->pota_enabled, 1);
  put(&w, c->port, 2);
  put(&w, c->revision, 4);
  text_put(&w, c->host, 96);
  text_put(&w, c->login, 20);
  put(&w, s->next_rule, 4);
  for (unsigned i = 0; i < s->watch_count; i++) {
    const sp_watch_t *v = s->watches + i;
    if (!sp_watch_valid(v))
      return 0;
    put(&w, v->id, 4);
    put(&w, v->revision, 4);
    put(&w, v->bands, 4);
    put(&w, v->modes, 2);
    put(&w, v->cooldown, 2);
    put(&w, v->sources, 1);
    put(&w, v->enabled, 1);
    put(&w, v->notify, 1);
    put(&w, v->base, 1);
    put(&w, v->sound, 1);
    put(&w, v->armed_utc, 8);
    text_put(&w, v->call, 20);
  }
  return seal(&w);
}
bool sp_rules_decode(const uint8_t *p, size_t n, sp_config_t *c, sp_model_t *s,
                     uint32_t *generation) {
  if (!p || !c || !s || !generation || !check(p, n, 0x53505731))
    return false;
  io_t r = {(uint8_t *)p, n - 4, 6, false};
  unsigned count = get(&r, 2);
  uint32_t gen = get(&r, 4);
  if (count > 64)
    return false;
  sp_config_t cfg = {0};
  cfg.cluster_enabled = boolean_get(&r);
  cfg.psk_enabled = boolean_get(&r);
  cfg.pota_enabled = boolean_get(&r);
  cfg.port = get(&r, 2);
  cfg.revision = get(&r, 4);
  text_get(&r, cfg.host, 96);
  text_get(&r, cfg.login, 20);
  uint32_t next = get(&r, 4);
  sp_watch_t rules[64];
  memset(rules, 0, sizeof(rules));
  for (unsigned i = 0; i < count; i++) {
    sp_watch_t *v = rules + i;
    v->id = get(&r, 4);
    v->revision = get(&r, 4);
    v->bands = get(&r, 4);
    v->modes = get(&r, 2);
    v->cooldown = get(&r, 2);
    v->sources = get(&r, 1);
    v->enabled = boolean_get(&r);
    v->notify = boolean_get(&r);
    v->base = boolean_get(&r);
    v->sound = boolean_get(&r);
    v->armed_utc = get(&r, 8);
    text_get(&r, v->call, 20);
    if (!v->id || !sp_watch_valid(v))
      return false;
    for (unsigned j = 0; j < i; j++)
      if (v->id == rules[j].id ||
          (!strcmp(v->call, rules[j].call) && v->base == rules[j].base))
        return false;
    if (v->id > next)
      return false;
  }
  if (r.bad || r.at != n - 4 || !cfg.port)
    return false;
  *c = cfg;
  memcpy(s->watches, rules, sizeof(rules));
  s->watch_count = count;
  s->next_rule = next;
  *generation = gen;
  return true;
}
static void report_put(io_t *w, const sp_report_t *p) {
  put(w, p->id, 8);
  put(w, p->hz, 8);
  put(w, p->provider_id, 8);
  put(w, p->precision_hz, 4);
  put(w, p->event_utc, 8);
  put(w, p->received_utc, 8);
  put(w, p->flags | SP_CACHED | SP_BASELINE, 2);
  put(w, p->source, 1);
  put(w, p->origin, 1);
  put(w, p->mode, 1);
  put(w, p->band, 1);
  put(w, (uint16_t)p->snr, 2);
  put(w, (uint16_t)p->wpm, 2);
  put(w, (uint32_t)lround(isfinite(p->latitude) ? p->latitude * 1000000. : 0),
      4);
  put(w, (uint32_t)lround(isfinite(p->longitude) ? p->longitude * 1000000. : 0),
      4);
  put(w,
      (uint32_t)lround(
          isfinite(p->reporter_latitude) ? p->reporter_latitude * 1000000. : 0),
      4);
  put(w,
      (uint32_t)lround(isfinite(p->reporter_longitude)
                           ? p->reporter_longitude * 1000000.
                           : 0),
      4);
  text_put(w, p->call, 20);
  text_put(w, p->reporter, 20);
  text_put(w, p->raw_mode, 12);
  text_put(w, p->grid, 9);
  text_put(w, p->park, 20);
  text_put(w, p->comment, 161);
}
static void report_get(io_t *r, sp_report_t *p) {
  memset(p, 0, sizeof(*p));
  p->id = get(r, 8);
  p->hz = get(r, 8);
  p->provider_id = get(r, 8);
  p->precision_hz = get(r, 4);
  p->event_utc = get(r, 8);
  p->received_utc = get(r, 8);
  p->flags = get(r, 2) | SP_CACHED | SP_BASELINE;
  p->source = get(r, 1);
  p->origin = get(r, 1);
  p->mode = get(r, 1);
  p->band = get(r, 1);
  p->snr = (int16_t)get(r, 2);
  p->wpm = (int16_t)get(r, 2);
  p->latitude = (int32_t)get(r, 4) / 1000000.f;
  p->longitude = (int32_t)get(r, 4) / 1000000.f;
  p->reporter_latitude = (int32_t)get(r, 4) / 1000000.f;
  p->reporter_longitude = (int32_t)get(r, 4) / 1000000.f;
  text_get(r, p->call, 20);
  text_get(r, p->reporter, 20);
  text_get(r, p->raw_mode, 12);
  text_get(r, p->grid, 9);
  text_get(r, p->park, 20);
  text_get(r, p->comment, 161);
}
size_t sp_history_encode(uint8_t *p, size_t n, const sp_model_t *s,
                         uint32_t generation) {
  if (!p || !s || s->evidence_count > 100)
    return 0;
  io_t w = {p, n, 0, false};
  header(&w, 0x53504831, generation, s->evidence_count);
  for (unsigned i = 0; i < s->evidence_count; i++) {
    unsigned at = (s->evidence_head + 100 - s->evidence_count + i) % 100;
    const sp_evidence_t *e = s->evidence + at;
    if (!sp_report_valid(&e->report))
      return 0;
    put(&w, e->rule, 4);
    put(&w, e->alert, 4);
    report_put(&w, &e->report);
  }
  return seal(&w);
}
bool sp_history_decode(const uint8_t *p, size_t n, sp_model_t *s,
                       uint32_t *generation) {
  if (!p || !s || !generation || !check(p, n, 0x53504831))
    return false;
  io_t r = {(uint8_t *)p, n - 4, 6, false};
  unsigned count = get(&r, 2);
  uint32_t gen = get(&r, 4);
  if (count > 100)
    return false;
  size_t start = r.at;
  for (unsigned i = 0; i < count; i++) {
    get(&r, 4);
    get(&r, 4);
    sp_report_t report;
    report_get(&r, &report);
    if (r.bad || !sp_report_valid(&report))
      return false;
  }
  if (r.at != n - 4)
    return false;
  r.at = start;
  s->evidence_count = s->evidence_head = 0;
  for (unsigned i = 0; i < count; i++) {
    uint32_t rule = get(&r, 4), alert = get(&r, 4);
    sp_report_t report;
    report_get(&r, &report);
    sp_evidence_add(s, rule, alert, &report);
  }
  *generation = gen;
  return true;
}
