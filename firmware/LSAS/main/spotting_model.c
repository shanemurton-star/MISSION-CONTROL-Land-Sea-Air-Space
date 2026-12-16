#include "spotting_model.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
static uint64_t hash(const void *p, size_t n, uint64_t h) {
  const unsigned char *b = p;
  for (size_t i = 0; i < n; i++)
    h = (h ^ b[i]) * 1099511628211ULL;
  return h;
}
void sp_text(char *out, size_t n, const char *in) {
  if (!n)
    return;
  size_t j = 0;
  for (size_t i = 0; in && in[i] && j + 1 < n; i++) {
    unsigned char c = in[i];
    if (c >= 32 && c < 127)
      out[j++] = c;
    else if (c == '\t' || c == '\r' || c == '\n')
      out[j++] = ' ';
  }
  out[j] = 0;
}
bool sp_call(char out[20], const char *in) {
  out[0] = 0;
  if (!in)
    return false;
  while (isspace((unsigned char)*in))
    in++;
  size_t n = strlen(in);
  while (n && isspace((unsigned char)in[n - 1]))
    n--;
  if (n < 3 || n > 19)
    return false;
  bool digit = false, letter = false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = toupper((unsigned char)in[i]);
    if (!isalnum(c) && c != '/' && c != '-')
      return false;
    if ((c == '/' || c == '-') &&
        (!i || i + 1 == n || !isalnum((unsigned char)in[i - 1])))
      return false;
    digit |= isdigit(c) != 0;
    letter |= isalpha(c) != 0;
    out[i] = c;
  }
  out[n] = 0;
  if (!digit || !letter) {
    out[0] = 0;
    return false;
  }
  return true;
}
static bool core(const char *p) {
  size_t n = strlen(p);
  if (n < 3 || n > 10)
    return false;
  bool digit = false, alpha_after = false;
  for (size_t i = 0; i < n; i++) {
    if (!isalnum((unsigned char)p[i]))
      return false;
    if (isdigit((unsigned char)p[i]))
      digit = true;
    else if (digit)
      alpha_after = true;
  }
  return digit && alpha_after;
}
bool sp_base(char out[20], const char *in) {
  char text[20];
  if (!sp_call(text, in))
    return false;
  if (strchr(text, '-'))
    return false;
  char *pieces[4];
  unsigned n = 0;
  char *p = text;
  pieces[n++] = p;
  while ((p = strchr(p, '/'))) {
    *p++ = 0;
    if (n == 4)
      return false;
    pieces[n++] = p;
  }
  int selected = -1;
  for (unsigned i = 0; i < n; i++)
    if (core(pieces[i])) {
      if (selected >= 0)
        return false;
      selected = i;
    }
  if (selected < 0)
    return false;
  for (unsigned i = 0; i < n; i++)
    if ((int)i != selected) {
      size_t len = strlen(pieces[i]);
      if (!len || len > 4)
        return false;
      for (size_t j = 0; j < len; j++)
        if (!isalnum((unsigned char)pieces[i][j]))
          return false;
    }
  snprintf(out, 20, "%s", pieces[selected]);
  return true;
}
bool sp_match_call(const char *rule, const char *call, bool base) {
  char a[20], b[20];
  if (!sp_call(a, rule) || !sp_call(b, call))
    return false;
  if (!strcmp(a, b))
    return true;
  if (!base)
    return false;
  char x[20], y[20];
  return sp_base(x, a) && sp_base(y, b) && !strcmp(x, y);
}
bool sp_frequency(const char *s, unsigned unit, uint64_t *hz) {
  if (!s || !hz || (unit != 1 && unit != 1000 && unit != 1000000))
    return false;
  while (*s == ' ')
    s++;
  uint64_t integer = 0, decimal = 0, scale = 1;
  unsigned digits = 0;
  while (isdigit((unsigned char)*s)) {
    if (integer > 100000000000ULL)
      return false;
    integer = integer * 10 + (*s++ - '0');
    digits++;
  }
  if (!digits)
    return false;
  if (*s == '.') {
    s++;
    unsigned n = 0;
    while (isdigit((unsigned char)*s)) {
      if (++n > 9)
        return false;
      decimal = decimal * 10 + (*s++ - '0');
      scale *= 10;
    }
  }
  while (*s == ' ')
    s++;
  if (*s || integer > UINT64_MAX / unit)
    return false;
  uint64_t fraction = decimal * unit;
  if (fraction % scale)
    return false;
  uint64_t result = integer * unit + fraction / scale;
  if (result < 100000 || result > 1300000000ULL)
    return false;
  *hz = result;
  return true;
}
unsigned sp_band(uint64_t f) {
  static const uint32_t edges[][2] = {
      {1800000, 2000000},     {3500000, 4000000},     {5000000, 5500000},
      {7000000, 7300000},     {10000000, 10200000},   {14000000, 14400000},
      {18000000, 18200000},   {21000000, 21500000},   {24000000, 25000000},
      {28000000, 30000000},   {50000000, 54000000},   {144000000, 148000000},
      {420000000, 450000000}, {219000000, 225000000}, {1240000000, 1300000000}};
  for (unsigned i = 0; i < 15; i++)
    if (f >= edges[i][0] && f <= edges[i][1])
      return i;
  return 15;
}
const char *sp_band_name(unsigned b) {
  const char *names[] = {"160m", "80m",   "60m",  "40m",  "30m", "20m",
                         "17m",  "15m",   "12m",  "10m",  "6m",  "2m",
                         "70cm", "1.25m", "23cm", "Other"};
  return names[b < 16 ? b : 15];
}
const char *sp_mode_name(unsigned m) {
  const char *names[] = {"Unknown", "CW",  "SSB", "FT8", "FT4",  "RTTY", "WSPR",
                         "JS8",     "PSK", "FM",  "AM",  "Data", "Other"};
  return names[m < SP_MODE_COUNT ? m : 0];
}
sp_mode_t sp_mode(const char *text) {
  for (unsigned i = 1; i < SP_MODE_COUNT; i++)
    if (!strcasecmp(text, sp_mode_name(i)))
      return i;
  if (!strcasecmp(text, "USB") || !strcasecmp(text, "LSB"))
    return SP_SSB;
  if (!strcasecmp(text, "PSK31") || !strcasecmp(text, "PSK63"))
    return SP_PSK;
  return SP_UNKNOWN;
}
int64_t sp_hhmm(const char *t, int64_t now) {
  if (!t || strlen(t) != 5 || t[4] != 'Z' || now < 1704067200)
    return 0;
  for (unsigned i = 0; i < 4; i++)
    if (!isdigit((unsigned char)t[i]))
      return 0;
  unsigned h = (t[0] - '0') * 10 + t[1] - '0',
           m = (t[2] - '0') * 10 + t[3] - '0';
  if (h > 23 || m > 59)
    return 0;
  int64_t at = now / 86400 * 86400 + h * 3600 + m * 60;
  if (at - now > 43200)
    at -= 86400;
  if (now - at > 43200)
    at += 86400;
  return at;
}
uint64_t sp_identity(const sp_report_t *p) {
  if (p->origin && p->provider_id) {
    uint64_t known =
        hash(&p->provider_id, 8, hash(&p->origin, 1, 1469598103934665603ULL));
    return known ? known : 1;
  }
  uint64_t h = hash(p->call, strlen(p->call), 1469598103934665603ULL);
  h = hash(p->reporter, strlen(p->reporter), h);
  h = hash(&p->hz, sizeof(p->hz), h);
  h = hash(&p->mode, 1, h);
  h = hash(&p->source, 1, h);
  h = hash(&p->event_utc, 8, h);
  if (!(p->flags & SP_EVENT)) {
    h = hash(p->park, strlen(p->park), h);
    h = hash(p->comment, strlen(p->comment), h);
  }
  return h ? h : 1;
}
bool sp_report_valid(const sp_report_t *p) {
  if (!p || !memchr(p->call, 0, 20) || !memchr(p->reporter, 0, 20) ||
      !memchr(p->comment, 0, sizeof(p->comment)) ||
      !memchr(p->raw_mode, 0, 12) || !memchr(p->park, 0, 20) ||
      !memchr(p->grid, 0, 9))
    return false;
  char call[20];
  if (!sp_call(call, p->call) || p->mode >= SP_MODE_COUNT || p->band >= 16 ||
      !p->source || p->source > SP_ALL_SOURCES || p->hz < 100000 ||
      p->hz > 1300000000ULL)
    return false;
  if ((p->flags & (SP_STATION | SP_PARK | SP_GRID)) &&
      (!isfinite(p->latitude) || !isfinite(p->longitude) ||
       fabsf(p->latitude) > 90 || fabsf(p->longitude) > 180))
    return false;
  if ((p->flags & SP_REPORTER) &&
      (!isfinite(p->reporter_latitude) || !isfinite(p->reporter_longitude) ||
       fabsf(p->reporter_latitude) > 90 || fabsf(p->reporter_longitude) > 180))
    return false;
  return true;
}
void sp_filter_default(sp_filter_t *f) {
  memset(f, 0, sizeof(*f));
  f->bands = SP_ALL_BANDS;
  f->modes = SP_ALL_MODES;
  f->sources = SP_ALL_SOURCES;
  f->age_minutes = 15;
}
bool sp_watch_valid(const sp_watch_t *w) {
  char call[20];
  return w && memchr(w->call, 0, 20) && sp_call(call, w->call) && w->bands &&
         !(w->bands & ~SP_ALL_BANDS) && w->modes &&
         !(w->modes & ~SP_ALL_MODES) && w->sources &&
         w->sources <= SP_ALL_SOURCES && w->cooldown >= 60 &&
         w->cooldown <= 3600;
}
uint32_t sp_watch_save(sp_model_t *s, const sp_watch_t *w) {
  if (!s || !sp_watch_valid(w))
    return 0;
  unsigned at = s->watch_count;
  char call[20];
  sp_call(call, w->call);
  for (unsigned i = 0; i < s->watch_count; i++) {
    if (w->id && s->watches[i].id == w->id)
      at = i;
    else if (!strcmp(s->watches[i].call, call) && s->watches[i].base == w->base)
      return 0;
  }
  if (at == s->watch_count && s->watch_count >= 64)
    return 0;
  if (w->id && at == s->watch_count)
    return 0;
  sp_watch_t next = *w;
  next.id = w->id ? w->id : ++s->next_rule;
  if (!next.id)
    next.id = ++s->next_rule;
  next.revision = at < s->watch_count ? s->watches[at].revision + 1 : 1;
  snprintf(next.call, 20, "%s", call);
  s->watches[at] = next;
  if (at == s->watch_count)
    s->watch_count++;
  /* Existing retained evidence may seed last-match history, never a new
   * notification. The ingest path alone decides whether a fresh event alerts.
   */
  const sp_report_t *latest = NULL;
  for (unsigned i = 0; i < s->count; i++) {
    const sp_report_t *p = s->reports + i;
    if (sp_watch_matches(&next, p) && !(p->flags & SP_FUTURE) &&
        (!latest || ((p->flags & SP_EVENT) && (latest->flags & SP_EVENT)
                         ? p->event_utc > latest->event_utc
                         : p->received_ms > latest->received_ms)))
      latest = p;
  }
  if (latest) {
    sp_report_t baseline = *latest;
    baseline.flags |= SP_BASELINE;
    sp_evidence_add(s, next.id, 0, &baseline);
  }
  s->revision++;
  return next.id;
}
bool sp_watch_delete(sp_model_t *s, uint32_t id) {
  for (unsigned i = 0; i < s->watch_count; i++)
    if (s->watches[i].id == id) {
      memmove(s->watches + i, s->watches + i + 1,
              (s->watch_count - i - 1) * sizeof(s->watches[0]));
      s->watch_count--;
      s->revision++;
      return true;
    }
  return false;
}
const sp_watch_t *sp_watch_for(const sp_model_t *s, const char *call) {
  const sp_watch_t *best = NULL;
  unsigned rank = 0;
  for (unsigned i = 0; i < s->watch_count; i++) {
    const sp_watch_t *w = s->watches + i;
    unsigned score =
        1 + (w->enabled ? 4 : 0) + (w->notify ? 2 : 0) + (!w->base ? 1 : 0);
    if (sp_match_call(w->call, call, w->base) && score > rank) {
      best = w;
      rank = score;
    }
  }
  return best;
}
bool sp_watch_matches(const sp_watch_t *w, const sp_report_t *p) {
  return w->enabled && sp_match_call(w->call, p->call, w->base) &&
         (w->bands & (1U << p->band)) && (w->modes & (1U << p->mode)) &&
         (w->sources & p->source);
}
bool sp_filter_match(const sp_model_t *s, const sp_report_t *p,
                     const sp_filter_t *f, int64_t now, uint64_t mono) {
  if (!(f->bands & (1U << p->band)) || !(f->modes & (1U << p->mode)) ||
      !(f->sources & p->source))
    return false;
  if (f->search[0]) {
    char normalized[20];
    size_t n = strlen(f->search);
    if (n >= 20)
      return false;
    for (size_t i = 0; i <= n; i++)
      normalized[i] = toupper((unsigned char)f->search[i]);
    if (!strstr(p->call, normalized))
      return false;
  }
  if (f->watched && !sp_watch_for(s, p->call))
    return false;
  uint64_t age =
      mono >= p->received_ms ? (mono - p->received_ms) / 1000 : UINT64_MAX;
  if ((p->flags & SP_EVENT) && now >= 1704067200) {
    if (p->event_utc > now + 60)
      return false;
    age = now > p->event_utc ? (uint64_t)(now - p->event_utc) : 0;
  }
  return age <= (uint64_t)f->age_minutes * 60;
}
void sp_evidence_add(sp_model_t *s, uint32_t rule, uint32_t alert,
                     const sp_report_t *p) {
  if (s->evidence_count && alert) {
    unsigned last = (s->evidence_head + SP_EVIDENCE_MAX - 1) % SP_EVIDENCE_MAX;
    if (s->evidence[last].rule == rule &&
        s->evidence[last].report.id == p->id && !s->evidence[last].alert) {
      s->evidence[last].alert = alert;
      s->revision++;
      return;
    }
  }
  sp_evidence_t *e = s->evidence + s->evidence_head;
  *e = (sp_evidence_t){.rule = rule, .alert = alert, .report = *p};
  s->evidence_head = (s->evidence_head + 1) % SP_EVIDENCE_MAX;
  if (s->evidence_count < SP_EVIDENCE_MAX)
    s->evidence_count++;
  s->revision++;
}
bool sp_evidence_find(const sp_model_t *s, uint32_t alert, sp_report_t *p) {
  for (unsigned n = 0; n < s->evidence_count; n++) {
    unsigned i = (s->evidence_head + SP_EVIDENCE_MAX - 1 - n) % SP_EVIDENCE_MAX;
    if (s->evidence[i].alert == alert) {
      *p = s->evidence[i].report;
      return true;
    }
  }
  return false;
}
bool sp_latest_match(const sp_model_t *s, uint32_t rule, sp_report_t *p) {
  bool found = false;
  for (unsigned n = 0; n < s->evidence_count; n++) {
    unsigned i = (s->evidence_head + SP_EVIDENCE_MAX - 1 - n) % SP_EVIDENCE_MAX;
    if (s->evidence[i].rule == rule) {
      const sp_report_t *candidate = &s->evidence[i].report;
      if (!found || (((candidate->flags & SP_EVENT) && (p->flags & SP_EVENT))
                         ? candidate->event_utc > p->event_utc
                         : candidate->received_utc > p->received_utc)) {
        *p = *candidate;
        found = true;
      }
    }
  }
  return found;
}
bool sp_ingest(sp_model_t *s, sp_report_t *p, int64_t now, uint64_t mono,
               sp_alert_fn alert, void *ctx) {
  if (!sp_report_valid(p))
    return false;
  if (now >= 1704067200 && s->clock_utc >= 1704067200 && mono >= s->clock_ms) {
    int64_t expected = s->clock_utc + (mono - s->clock_ms) / 1000;
    if (llabs(now - expected) > 60)
      s->clock_guard_until = mono + 60000;
  }
  if (now >= 1704067200) {
    s->clock_utc = now;
    s->clock_ms = mono;
  }
  if (mono < s->clock_guard_until)
    p->flags |= SP_BASELINE;
  p->id = sp_identity(p);
  int update = -1;
  for (unsigned n = 0; n < s->count; n++) {
    unsigned i = (s->head + SP_REPORT_MAX - 1 - n) % SP_REPORT_MAX;
    if (s->reports[i].id != p->id)
      continue;
    if (p->origin && p->provider_id && p->event_utc > s->reports[i].event_utc) {
      p->source |= s->reports[i].source;
      update = i;
      break;
    }
    if (p->origin && p->provider_id && s->reports[i].source != p->source) {
      s->reports[i].source |= p->source;
      s->revision++;
    }
    s->duplicates++;
    return false;
  }
  p->received_ms = mono;
  s->accepted++;
  for (unsigned i = 0; i < s->watch_count; i++) {
    const sp_watch_t *w = s->watches + i;
    if (!sp_watch_matches(w, p))
      continue;
    sp_evidence_add(s, w->id, 0, p);
    if (!w->notify || !alert || p->event_utc < w->armed_utc ||
        !(p->flags & SP_EVENT) ||
        (p->flags & (SP_BASELINE | SP_CACHED | SP_FUTURE)) ||
        now < 1704067200 || p->event_utc > now + 30 || now - p->event_utc > 300)
      continue;
    uint64_t key =
        hash(&w->id, 4, hash(p->call, strlen(p->call), 1469598103934665603ULL));
    key = hash(&p->band, 1, hash(&p->mode, 1, key));
    unsigned slot = SP_LEDGER_MAX;
    for (unsigned j = 0; j < SP_LEDGER_MAX; j++)
      if (s->ledger[j].key == key) {
        slot = j;
        break;
      }
    if (slot < SP_LEDGER_MAX) {
      sp_ledger_t *l = s->ledger + slot;
      if (p->event_utc <= l->event || mono < l->last_ms ||
          (l->revision == w->revision &&
           mono - l->last_ms < (uint64_t)w->cooldown * 1000))
        continue;
    } else
      for (unsigned j = 0; j < SP_LEDGER_MAX; j++)
        if (!s->ledger[j].key || (mono >= s->ledger[j].last_ms &&
                                  mono - s->ledger[j].last_ms > 3600000)) {
          slot = j;
          break;
        }
    if (slot == SP_LEDGER_MAX) {
      s->suppressed++;
      continue;
    }
    uint64_t episode = hash(&p->event_utc, 8, hash(&p->id, 8, key));
    uint32_t id = (uint32_t)(episode ^ (episode >> 32));
    if (alert(ctx, w, p, id ? id : 1))
      s->ledger[slot] = (sp_ledger_t){key, mono, p->event_utc, w->revision};
    else
      s->suppressed++;
  }
  if (update >= 0)
    s->reports[update] = *p;
  else {
    s->reports[s->head] = *p;
    s->head = (s->head + 1) % SP_REPORT_MAX;
    if (s->count < SP_REPORT_MAX)
      s->count++;
    else
      s->evicted++;
  }
  s->revision++;
  return true;
}
bool sp_grid(const char *g, float *lat, float *lon) {
  size_t n = g ? strlen(g) : 0;
  if ((n != 4 && n != 6) || toupper(g[0]) < 'A' || toupper(g[0]) > 'R' ||
      toupper(g[1]) < 'A' || toupper(g[1]) > 'R' ||
      !isdigit((unsigned char)g[2]) || !isdigit((unsigned char)g[3]))
    return false;
  *lon = (toupper(g[0]) - 'A') * 20 + (g[2] - '0') * 2 - 180 + 1;
  *lat = (toupper(g[1]) - 'A') * 10 + (g[3] - '0') - 90 + .5;
  if (n == 6) {
    if (toupper(g[4]) < 'A' || toupper(g[4]) > 'X' || toupper(g[5]) < 'A' ||
        toupper(g[5]) > 'X')
      return false;
    *lon -= 1;
    *lat -= .5;
    *lon += (toupper(g[4]) - 'A') / 12.f + 1 / 24.f;
    *lat += (toupper(g[5]) - 'A') / 24.f + 1 / 48.f;
  }
  return true;
}

int64_t sp_iso_utc(const char *text) {
  if (!text)
    return 0;
  int y, m, d, h, n, s;
  char tail = 0;
  if (sscanf(text, "%4d-%2d-%2dT%2d:%2d:%2d%c", &y, &m, &d, &h, &n, &s, &tail) <
          6 ||
      y < 2024 || y > 2100 || m < 1 || m > 12 || h < 0 || h > 23 || n < 0 ||
      n > 59 || s < 0 || s > 59)
    return 0;
  const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
  if (d < 1 || d > days[m - 1] + (m == 2 && leap))
    return 0;
  size_t len = strlen(text);
  if (len < 19)
    return 0;
  if (len > 19) {
    const char *p = text + 19;
    if (*p == '.') {
      p++;
      if (!isdigit((unsigned char)*p))
        return 0;
      while (isdigit((unsigned char)*p))
        p++;
    }
    if (*p == 'Z')
      p++;
    if (*p)
      return 0;
  }
  int year = y - (m <= 2);
  int era = year / 400;
  unsigned yy = year - era * 400, mp = m + (m > 2 ? -3 : 9);
  int64_t day = era * 146097 +
                (yy * 365 + yy / 4 - yy / 100 + (153 * mp + 2) / 5 + d - 1) -
                719468;
  return day * 86400 + h * 3600 + n * 60 + s;
}
