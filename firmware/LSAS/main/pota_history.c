#include "pota_history.h"
#include "adif_time.h"
#include "cJSON.h"
#include "pota_catalogue.h"
#include "pota_park_metadata.h"
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define alloc(n, s) heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static void cooperate(unsigned n) {
  if (!(n % 32))
    vTaskDelay(1);
}
#else
#define alloc(n, s) calloc(n, s)
static void cooperate(unsigned n) { (void)n; }
#endif
/* Explicit wire records: no compiler struct/ABI dependencies, schema and CRC.
 */
#define HEADER 96U
#define PARK_BYTES 232U
#define REL_BYTES 136U
#define HASH_SIZE 32768U
#define KEYS 262144U
#define NONE UINT32_MAX
static void put32(uint8_t *p, uint32_t v) {
  for (unsigned i = 0; i < 4; i++)
    p[i] = (uint8_t)(v >> (8 * i));
}
static uint32_t get32(const uint8_t *p) {
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; i++)
    v |= (uint32_t)p[i] << (8 * i);
  return v;
}
static void put64(uint8_t *p, uint64_t v) {
  put32(p, v);
  put32(p + 4, v >> 32);
}
static uint64_t get64(const uint8_t *p) {
  return get32(p) | ((uint64_t)get32(p + 4) << 32);
}
static uint32_t crc_add(uint32_t c, const void *data, size_t n) {
  const uint8_t *p = data;
  while (n--) {
    c ^= *p++;
    for (unsigned i = 0; i < 8; i++)
      c = (c >> 1) ^ ((0 - (c & 1)) & 0xedb88320);
  }
  return c;
}
static uint64_t hash(const void *data, size_t n) {
  const uint8_t *p = data;
  uint64_t h = 1469598103934665603ULL;
  while (n--) {
    h ^= *p++;
    h *= 1099511628211ULL;
  }
  return h ? h : 1;
}
static void text(char *out, size_t n, const char *s) {
  snprintf(out, n, "%s", s ? s : "");
}
static bool normalize(const char *s, char *out, size_t n, bool reference) {
  if (!s)
    return false;
  while (isspace((unsigned char)*s))
    s++;
  size_t len = strlen(s);
  while (len && isspace((unsigned char)s[len - 1]))
    len--;
  if (!len || len >= n)
    return false;
  bool dash = false, digit = false;
  for (size_t i = 0; i < len; i++) {
    unsigned char c = toupper((unsigned char)s[i]);
    if (!isalnum(c) && c != '-' && (!(!reference && c == '/')))
      return false;
    if (c == '-')
      dash = true;
    if (isdigit(c))
      digit = true;
    out[i] = c;
  }
  out[len] = 0;
  return digit && (!reference || dash);
}
bool ph_reference(const char *s, char out[PH_REF]) {
  return normalize(s, out, PH_REF, true);
}
bool ph_station(const char *s, char out[20]) {
  return normalize(s, out, 20, false);
}
static bool date_valid(uint32_t d) {
  unsigned y = d / 10000, m = d / 100 % 100, day = d % 100;
  static const unsigned days[] = {31, 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
  return y >= 1900 && y <= 2199 && m >= 1 && m <= 12 && day >= 1 &&
         day <= days[m - 1] + (m == 2 && (!(y % 4) && (y % 100 || !(y % 400))));
}
static void park_encode(const ph_park_t *p, uint8_t b[PARK_BYTES]) {
  memset(b, 0, PARK_BYTES);
  memcpy(b, p->reference, PH_REF);
  memcpy(b + 20, p->name, 96);
  memcpy(b + 116, p->region, 48);
  put32(b + 164, p->contacts);
  put32(b + 168, p->first);
  put32(b + 172, p->last);
  put32(b + 176, p->head);
  put32(b + 180, (uint32_t)(int32_t)llround(p->latitude * 1e6));
  put32(b + 184, (uint32_t)(int32_t)llround(p->longitude * 1e6));
  b[188] = p->role;
  b[189] = p->contacts_known;
  b[190] = p->coordinates;
  put32(b + 228, crc_add(~0U, b, 228) ^ ~0U);
}
static bool park_decode(const uint8_t b[PARK_BYTES], ph_park_t *p) {
  if ((crc_add(~0U, b, 228) ^ ~0U) != get32(b + 228) || !memchr(b, 0, 20) ||
      !memchr(b + 20, 0, 96) || !memchr(b + 116, 0, 48))
    return false;
  memset(p, 0, sizeof(*p));
  text(p->reference, 20, (const char *)b);
  text(p->name, 96, (const char *)b + 20);
  text(p->region, 48, (const char *)b + 116);
  p->contacts = get32(b + 164);
  p->first = get32(b + 168);
  p->last = get32(b + 172);
  p->head = get32(b + 176);
  p->latitude = (int32_t)get32(b + 180) / 1e6;
  p->longitude = (int32_t)get32(b + 184) / 1e6;
  p->role = b[188];
  p->contacts_known = b[189];
  p->coordinates = b[190];
  char r[20];
  return p->role <= PH_ACTIVATED && ph_reference(p->reference, r) &&
         (!p->first || date_valid(p->first)) &&
         (!p->last || date_valid(p->last)) &&
         (!p->coordinates ||
          (fabs(p->latitude) <= 90 && fabs(p->longitude) <= 180));
}
static void contact_encode(const ph_contact_t *q, uint32_t next,
                           uint8_t b[REL_BYTES]) {
  memset(b, 0, REL_BYTES);
  put32(b, next);
  put64(b + 4, q->id);
  put32(b + 12, q->date);
  put32(b + 16, q->time);
  memcpy(b + 20, q->call, 20);
  memcpy(b + 40, q->station, 20);
  memcpy(b + 60, q->band, 10);
  memcpy(b + 70, q->mode, 16);
  memcpy(b + 86, q->submode, 16);
  memcpy(b + 102, q->sent, 8);
  memcpy(b + 110, q->received, 8);
  b[118] = q->minute_precision;
  put32(b + 132, crc_add(~0U, b, 132) ^ ~0U);
}
static bool contact_decode(const uint8_t b[REL_BYTES], ph_contact_t *q) {
  if ((crc_add(~0U, b, 132) ^ ~0U) != get32(b + 132))
    return false;
  const unsigned offsets[] = {20, 40, 60, 70, 86, 102, 110},
                 sizes[] = {20, 20, 10, 16, 16, 8, 8};
  for (unsigned i = 0; i < 7; i++)
    if (!memchr(b + offsets[i], 0, sizes[i]))
      return false;
  memset(q, 0, sizeof(*q));
  q->id = get64(b + 4);
  q->date = get32(b + 12);
  q->time = get32(b + 16);
  text(q->call, 20, (const char *)b + 20);
  text(q->station, 20, (const char *)b + 40);
  text(q->band, 10, (const char *)b + 60);
  text(q->mode, 16, (const char *)b + 70);
  text(q->submode, 16, (const char *)b + 86);
  text(q->sent, 8, (const char *)b + 102);
  text(q->received, 8, (const char *)b + 110);
  q->minute_precision = b[118];
  return q->id && date_valid(q->date) && q->time / 10000 < 24 &&
         q->time / 100 % 100 < 60 && q->time % 100 < 60;
}
typedef struct {
  char ref[20];
  uint32_t ordinal, head, count, first, last;
  uint8_t role;
} entry_t;
typedef struct {
  FILE *f;
  entry_t *index;
  uint64_t *keys, *qso_keys;
  unsigned parks, relations, counts[3];
  const char *station;
} builder_t;
static bool relation(builder_t *b, const char *reference, unsigned role,
                     const ph_contact_t *q) {
  char ref[20];
  if (!ph_reference(reference, ref))
    return false;
  unsigned slot = (unsigned)hash(ref, strlen(ref)) & (HASH_SIZE - 1);
  while (b->index[slot].ref[0] &&
         (b->index[slot].role != role || strcmp(b->index[slot].ref, ref)))
    slot = (slot + 1) & (HASH_SIZE - 1);
  entry_t *e = &b->index[slot];
  if (!e->ref[0]) {
    if (b->parks >= PH_MAX_PARKS)
      return false;
    text(e->ref, 20, ref);
    e->role = role;
    e->ordinal = b->parks++;
    e->head = NONE;
  }
  if (b->relations >= PH_MAX_RELATIONS)
    return false;
  uint8_t bytes[REL_BYTES];
  contact_encode(q, e->head, bytes);
  if (fseek(b->f,
            HEADER + (long)PH_MAX_PARKS * PARK_BYTES +
                (long)b->relations * REL_BYTES,
            SEEK_SET) ||
      fwrite(bytes, 1, REL_BYTES, b->f) != REL_BYTES)
    return false;
  e->head = b->relations++;
  e->count++;
  if (!e->first || q->date < e->first)
    e->first = q->date;
  if (q->date > e->last)
    e->last = q->date;
  return true;
}
static bool add_relation(builder_t *b, const char *ref, unsigned role,
                         const ph_contact_t *q, bool *duplicate) {
  char identity[96];
  snprintf(identity, sizeof(identity), "%llu|%u|%s", (unsigned long long)q->id,
           role, ref);
  uint64_t key = hash(identity, strlen(identity));
  unsigned n = key & (KEYS - 1);
  while (b->keys[n] && b->keys[n] != key)
    n = (n + 1) & (KEYS - 1);
  *duplicate = b->keys[n] != 0;
  if (*duplicate)
    return true;
  if (!relation(b, ref, role, q))
    return false;
  b->keys[n] = key;
  unsigned roles[] = {role, 2};
  for (unsigned k = 0; k < 2; k++) {
    uint64_t *set = b->qso_keys + roles[k] * KEYS;
    unsigned slot = q->id & (KEYS - 1);
    while (set[slot] && set[slot] != q->id)
      slot = (slot + 1) & (KEYS - 1);
    if (!set[slot]) {
      set[slot] = q->id;
      b->counts[roles[k]]++;
    }
  }
  return true;
}
static bool seed_prior(builder_t *b, FILE *prior) {
  uint8_t header[HEADER];
  rewind(prior);
  if (fread(header, 1, HEADER, prior) != HEADER)
    return false;
  unsigned relations = get32(header + 44);
  for (unsigned i = 0; i < get32(header + 40); i++) {
    uint8_t wire[PARK_BYTES];
    ph_park_t p;
    if (fseek(prior, HEADER + (long)i * PARK_BYTES, SEEK_SET) ||
        fread(wire, 1, PARK_BYTES, prior) != PARK_BYTES ||
        !park_decode(wire, &p))
      return false;
    uint32_t next = p.head;
    for (unsigned j = 0; next != NONE && j < p.contacts; j++) {
      uint8_t data[REL_BYTES];
      ph_contact_t q;
      bool duplicate;
      if (next >= relations ||
          fseek(prior,
                HEADER + (long)PH_MAX_PARKS * PARK_BYTES +
                    (long)next * REL_BYTES,
                SEEK_SET) ||
          fread(data, 1, REL_BYTES, prior) != REL_BYTES ||
          !contact_decode(data, &q) ||
          !add_relation(b, p.reference, p.role, &q, &duplicate))
        return false;
      next = get32(data);
      cooperate(j);
    }
    cooperate(i);
  }
  return true;
}
/* Length-aware streaming ADIF; arbitrary unknown values are skipped, never
 * truncated into refs. */
typedef struct {
  ph_contact_t q;
  char refs[256], own[256], sig[24], sig_info[256], my_sig[24], my_info[256];
  bool any, valid, time_present, date_present;
} record_t;
static bool field(char *out, size_t size, const char *s) {
  if (strlen(s) >= size)
    return false;
  text(out, size, s);
  return true;
}
static bool apply(record_t *r, const char *name, const char *s) {
#define F(n, d)                                                                \
  if (!strcasecmp(name, n))                                                    \
  return field(r->d, sizeof(r->d), s)
  F("CALL", q.call);
  F("STATION_CALLSIGN", q.station);
  F("BAND", q.band);
  F("MODE", q.mode);
  F("SUBMODE", q.submode);
  F("RST_SENT", q.sent);
  F("RST_RCVD", q.received);
  F("POTA_REF", refs);
  F("MY_POTA_REF", own);
  F("SIG", sig);
  F("SIG_INFO", sig_info);
  F("MY_SIG", my_sig);
  F("MY_SIG_INFO", my_info);
#undef F
  if (!strcasecmp(name, "QSO_DATE")) {
    if (strlen(s) != 8)
      return false;
    for (unsigned i = 0; i < 8; i++)
      if (!isdigit((unsigned char)s[i]))
        return false;
    r->q.date = strtoul(s, NULL, 10);
    r->date_present = true;
    return date_valid(r->q.date);
  }
  if (!strcasecmp(name, "TIME_ON")) {
    r->time_present = true;
    r->q.minute_precision = strlen(s) == 4;
    uint32_t parsed;
    bool ok = adif_time_parse(s, &parsed);
    if (ok)
      r->q.time = parsed;
    return ok;
  }
  return true;
}
static bool attributed(builder_t *b, record_t *r, ph_import_report_t *report,
                       char *error, size_t n) {
  report->parsed++;
  if (!r->valid || !r->q.call[0] || !r->date_present || !r->time_present) {
    text(error, n, "Invalid ADIF QSO/date/time; previous history retained");
    return false;
  }
  char station[20];
  if (!ph_station(r->q.station, station) || strcmp(station, b->station)) {
    report->foreign++;
    return true;
  }
  text(r->q.station, 20, station);
  for (char *p = r->q.call; *p; p++)
    *p = toupper((unsigned char)*p);
  for (char *p = r->q.band; *p; p++)
    *p = toupper((unsigned char)*p);
  for (char *p = r->q.mode; *p; p++)
    *p = toupper((unsigned char)*p);
  if (!r->refs[0] && !strcasecmp(r->sig, "POTA"))
    text(r->refs, sizeof(r->refs), r->sig_info);
  if (!r->own[0] && !strcasecmp(r->my_sig, "POTA"))
    text(r->own, sizeof(r->own), r->my_info);
  if (!r->refs[0] && !r->own[0]) {
    report->unattributed++;
    return true;
  }
  /* Core QSO identity is independent of park/role; relation identities include
   * both. */
  char identity[160];
  snprintf(identity, sizeof(identity), "%s|%s|%u|%u|%s|%s|%s", r->q.station,
           r->q.call, r->q.date, r->q.time, r->q.band, r->q.mode, r->q.submode);
  r->q.id = hash(identity, strlen(identity));
  bool new_qso = false;
  char *lists[] = {r->refs, r->own};
  for (unsigned role = 0; role < 2; role++) {
    char *save = NULL;
    for (char *ref = strtok_r(lists[role], ",", &save); ref;
         ref = strtok_r(NULL, ",", &save)) {
      char canonical[20];
      if (!ph_reference(ref, canonical)) {
        text(error, n,
             "Invalid/overlong park reference; previous history retained");
        return false;
      }
      bool duplicate;
      if (!add_relation(b, canonical, role, &r->q, &duplicate)) {
        text(error, n,
             "History capacity or SD write failure; previous history retained");
        return false;
      }
      if (duplicate)
        report->duplicates++;
      else
        new_qso = true;
    }
  }
  if (new_qso)
    report->accepted++;
  return true;
}
static bool import_adif(builder_t *b, FILE *in, ph_import_report_t *report,
                        char *error, size_t n) {
  record_t r = {.valid = true};
  int c;
  unsigned processed = 0;
  while ((c = fgetc(in)) != EOF) {
    if (c != '<')
      continue;
    char tag[96];
    unsigned i = 0;
    while ((c = fgetc(in)) != EOF && c != '>') {
      if (i >= sizeof(tag) - 1) {
        text(error, n, "Overlong ADIF tag");
        return false;
      }
      tag[i++] = c;
    }
    if (c == EOF) {
      text(error, n, "Truncated ADIF tag");
      return false;
    }
    tag[i] = 0;
    if (!strcasecmp(tag, "EOH")) {
      memset(&r, 0, sizeof(r));
      r.valid = true;
      continue;
    }
    if (!strcasecmp(tag, "EOR")) {
      if (r.any && !attributed(b, &r, report, error, n))
        return false;
      memset(&r, 0, sizeof(r));
      r.valid = true;
      cooperate(++processed);
      continue;
    }
    char *colon = strchr(tag, ':');
    if (!colon) {
      text(error, n, "Invalid ADIF field");
      return false;
    }
    *colon++ = 0;
    char *end;
    unsigned long len = strtoul(colon, &end, 10);
    if (end == colon || (*end && *end != ':') || len > 1048576) {
      text(error, n, "Invalid ADIF field length");
      return false;
    }
    char value[256];
    bool oversized = len >= sizeof(value);
    for (unsigned long j = 0; j < len; j++) {
      c = fgetc(in);
      if (c == EOF) {
        text(error, n, "Truncated ADIF value");
        return false;
      }
      if (!oversized)
        value[j] = (char)c;
    }
    value[oversized ? 0 : len] = 0;
    /* Oversized unknown COMMENT/NOTES are safely skipped; supported fields fail
     * validation. */
    if (oversized) {
      const char *names[] = {"CALL",     "STATION_CALLSIGN",
                             "POTA_REF", "MY_POTA_REF",
                             "SIG_INFO", "MY_SIG_INFO",
                             "TIME_ON",  "QSO_DATE",
                             "BAND",     "MODE",
                             "SUBMODE",  "RST_SENT",
                             "RST_RCVD", "SIG",
                             "MY_SIG"};
      for (unsigned j = 0; j < sizeof(names) / sizeof(*names); j++)
        if (!strcasecmp(tag, names[j]))
          r.valid = false;
    } else
      r.valid = apply(&r, tag, value) && r.valid;
    r.any = true;
  }
  if (ferror(in) || r.any) {
    text(error, n, "ADIF missing final EOR or read failed");
    return false;
  }
  return true;
}
/* Deliberately app-owned JSONL interchange, not an assumed official POTA
 * export. */
static const cJSON *item(const cJSON *j, const char *n) {
  return cJSON_GetObjectItemCaseSensitive(j, n);
}
static const char *string(const cJSON *j, const char *n) {
  const cJSON *v = item(j, n);
  return cJSON_IsString(v) ? v->valuestring : "";
}
static bool import_summary(builder_t *b, FILE *in, ph_import_report_t *report,
                           char *error, size_t n) {
  char line[2048];
  if (!fgets(line, sizeof(line), in))
    return false;
  char *start = line;
  if (!memcmp(start, "\xef\xbb\xbf", 3))
    start += 3;
  cJSON *h = cJSON_ParseWithOpts(start, NULL, true);
  bool valid = h && cJSON_IsNumber(item(h, "schema")) &&
               item(h, "schema")->valuedouble == 1 &&
               !strcmp(string(h, "format"), "mission-control-park-summary") &&
               !strcmp(string(h, "station"), b->station) &&
               !strcmp(string(h, "completeness"), "partial");
  cJSON_Delete(h);
  if (!valid) {
    text(error, n,
         "Summary header/schema/operator invalid; use documented schema 1");
    return false;
  }
  while (fgets(line, sizeof(line), in)) {
    if (!strchr(line, '\n') && !feof(in)) {
      text(error, n, "Summary line too long");
      return false;
    }
    if (!strcmp(line, "\n"))
      continue;
    cJSON *j = cJSON_ParseWithOpts(line, NULL, true);
    ph_park_t p = {.head = NONE};
    const char *role = string(j, "role");
    valid = j && ph_reference(string(j, "reference"), p.reference) &&
            (!strcmp(role, "hunted") || !strcmp(role, "activated")) &&
            strlen(string(j, "name")) < sizeof(p.name) &&
            strlen(string(j, "region")) < sizeof(p.region);
    p.role = !strcmp(role, "activated") ? PH_ACTIVATED : PH_HUNTED;
    text(p.name, sizeof(p.name), string(j, "name"));
    text(p.region, sizeof(p.region), string(j, "region"));
    const cJSON *v = item(j, "contacts");
    if (v) {
      valid = valid && cJSON_IsNumber(v) && v->valuedouble >= 0 &&
              v->valuedouble <= 100000000 &&
              floor(v->valuedouble) == v->valuedouble;
      p.contacts_known = true;
      p.contacts = valid ? (uint32_t)v->valuedouble : 0;
    }
    const char *dates[] = {"first_date", "last_date"};
    unsigned *d[] = {&p.first, &p.last};
    for (unsigned k = 0; k < 2; k++) {
      v = item(j, dates[k]);
      if (v) {
        valid = valid && cJSON_IsNumber(v) && v->valuedouble >= 19000101 &&
                v->valuedouble <= 21991231 &&
                floor(v->valuedouble) == v->valuedouble;
        if (valid) {
          *d[k] = v->valuedouble;
          valid = date_valid(*d[k]);
        }
      }
    }
    valid = valid && (!p.first || !p.last || p.first <= p.last);
    const cJSON *lat = item(j, "latitude"), *lon = item(j, "longitude");
    if (lat || lon) {
      valid = valid && cJSON_IsNumber(lat) && cJSON_IsNumber(lon);
      if (valid) {
        p.latitude = lat->valuedouble;
        p.longitude = lon->valuedouble;
        p.coordinates = isfinite(p.latitude) && isfinite(p.longitude) &&
                        fabs(p.latitude) <= 90 && fabs(p.longitude) <= 180;
        valid = p.coordinates;
      }
    }
    if (!valid || b->parks >= PH_MAX_PARKS) {
      cJSON_Delete(j);
      text(
          error, n,
          "Invalid summary row or 10000-park limit; previous history retained");
      return false;
    }
    unsigned slot = hash(p.reference, strlen(p.reference)) & (HASH_SIZE - 1);
    while (b->index[slot].ref[0] && (strcmp(b->index[slot].ref, p.reference) ||
                                     b->index[slot].role != p.role))
      slot = (slot + 1) & (HASH_SIZE - 1);
    if (b->index[slot].ref[0]) {
      cJSON_Delete(j);
      text(error, n,
           "Duplicate summary reference/role; resolve conflicting rows before "
           "import");
      return false;
    }
    text(b->index[slot].ref, 20, p.reference);
    b->index[slot].role = p.role;
    uint8_t wire[PARK_BYTES];
    park_encode(&p, wire);
    valid = !fseek(b->f, HEADER + (long)b->parks * PARK_BYTES, SEEK_SET) &&
            fwrite(wire, 1, PARK_BYTES, b->f) == PARK_BYTES;
    cJSON_Delete(j);
    if (!valid)
      return false;
    b->parks++;
    report->parsed++;
    report->accepted++;
    cooperate(b->parks);
  }
  return !ferror(in);
}
static bool path(char *out, size_t n, const char *dir, const char *station,
                 ph_source_t source, unsigned slot) {
  char call[20];
  if (!ph_station(station, call) || strcmp(call, station) || source > PH_QRZ)
    return false; /* slash is legal in callsign but never in filename */
  for (char *p = call; *p; p++)
    if (*p == '/')
      *p = '_';
  return snprintf(out, n, "%s/%s-%s-%u.ph1", dir, call,
                  source == PH_LOCAL_ADIF ? "local"
                  : source == PH_QRZ      ? "qrz"
                                          : "summary",
                  slot) < (int)n;
}
static bool validate(FILE *f, const char *station, ph_source_t source,
                     uint8_t h[HEADER]) {
  rewind(f);
  if (fread(h, 1, HEADER, f) != HEADER || memcmp(h, "MCPH1", 5) ||
      get32(h + 8) != 1 || (crc_add(~0U, h, 92) ^ ~0U) != get32(h + 92) ||
      !memchr(h + 16, 0, 20) || strcmp((char *)h + 16, station) ||
      h[36] != source || get32(h + 40) > PH_MAX_PARKS ||
      get32(h + 44) > PH_MAX_RELATIONS)
    return false;
  uint32_t size = get32(h + 60);
  if (size != HEADER + PH_MAX_PARKS * PARK_BYTES + get32(h + 44) * REL_BYTES)
    return false;
  uint32_t crc = ~0U;
  uint8_t block[1024];
  size_t remain = size - HEADER;
  while (remain) {
    size_t n = remain < sizeof(block) ? remain : sizeof(block);
    if (fread(block, 1, n, f) != n)
      return false;
    crc = crc_add(crc, block, n);
    remain -= n;
    cooperate((size - remain) / 1024);
  }
  return (crc ^ ~0U) == get32(h + 64) && fgetc(f) == EOF;
}
typedef struct {
  char path[256];
  uint8_t header[HEADER];
  long size;
  time_t modified;
  bool valid;
} validation_t;
static validation_t validated[6];
static bool validate_cached(FILE *f, const char *filename, const char *station,
                            ph_source_t source, uint8_t h[HEADER],
                            unsigned slot) {
  struct stat st;
  uint8_t candidate[HEADER];
  validation_t *c = &validated[slot];
  if (fstat(fileno(f), &st) || fread(candidate, 1, HEADER, f) != HEADER)
    return false;
  if (c->valid && !strcmp(c->path, filename) && c->size == st.st_size &&
      c->modified == st.st_mtime && !memcmp(c->header, candidate, HEADER)) {
    memcpy(h, candidate, HEADER);
    return true;
  }
  if (!validate(f, station, source, h)) {
    c->valid = false;
    return false;
  }
  text(c->path, sizeof(c->path), filename);
  memcpy(c->header, h, HEADER);
  c->size = st.st_size;
  c->modified = st.st_mtime;
  c->valid = true;
  return true;
}
static FILE *open_latest(const char *dir, const char *station,
                         ph_source_t source, uint8_t h[HEADER],
                         unsigned *slot) {
  FILE *best = NULL;
  uint32_t generation = 0;
  for (unsigned i = 0; i < 2; i++) {
    char filename[256];
    uint8_t candidate[HEADER];
    if (!path(filename, sizeof(filename), dir, station, source, i))
      continue;
    FILE *f = fopen(filename, "rb");
    if (!f)
      continue;
    if (validate_cached(f, filename, station, source, candidate,
                        i + source * 2) &&
        (!best || get32(candidate + 12) > generation)) {
      if (best)
        fclose(best);
      best = f;
      generation = get32(candidate + 12);
      memcpy(h, candidate, HEADER);
      if (slot)
        *slot = i;
    } else
      fclose(f);
  }
  return best;
}
static bool import_common(const char *dir, const char *station,
                          ph_source_t source, FILE *input, int64_t now,
                          ph_import_report_t *report, char *error, size_t n,
                          bool merge) {
  memset(report, 0, sizeof(*report));
  if ((unsigned)source > PH_QRZ) {
    text(error, n, "Unsupported history source");
    return false;
  }
  text(error, n, "Import failed; previous history retained");
  char call[20];
  if (!input || !ph_station(station, call) || strcmp(call, station))
    return false;
  mkdir(dir, 0775);
  uint8_t old[HEADER] = {0};
  unsigned slot = 1;
  FILE *prior = open_latest(dir, station, source, old, &slot);
  if (prior && !merge) {
    fclose(prior);
    prior = NULL;
  }
  char filename[256], temporary[272];
  if (!path(filename, sizeof(filename), dir, station, source, 1 - slot))
    return false;
  snprintf(temporary, sizeof(temporary), "%s.tmp", filename);
  validated[1 - slot + source * 2].valid = false;
  FILE *f = fopen(temporary, "w+b");
  if (!f) {
    if (prior)
      fclose(prior);
    text(error, n, "SD history is not writable; previous history retained");
    return false;
  }
  uint8_t zero[1024] = {0};
  unsigned remain = HEADER + PH_MAX_PARKS * PARK_BYTES;
  bool ok = true;
  while (remain) {
    unsigned count = remain < sizeof(zero) ? remain : sizeof(zero);
    if (fwrite(zero, 1, count, f) != count) {
      ok = false;
      break;
    }
    remain -= count;
    cooperate(remain / 1024);
  }
  builder_t b = {.f = f, .station = station};
  b.index = alloc(HASH_SIZE, sizeof(*b.index));
  if (source != PH_PARK_SUMMARY) {
    b.keys = alloc(KEYS, sizeof(*b.keys));
    b.qso_keys = alloc(KEYS * 3, sizeof(*b.qso_keys));
  }
  if (!b.index || (source != PH_PARK_SUMMARY && (!b.keys || !b.qso_keys))) {
    ok = false;
    text(error, n, "Not enough external memory; previous history retained");
  }
  if (ok)
    ok = source != PH_PARK_SUMMARY
             ? import_adif(&b, input, report, error, n)
             : import_summary(&b, input, report, error, n);
  if (ok && prior)
    ok = seed_prior(&b, prior);
  if (prior) {
    fclose(prior);
    prior = NULL;
  }
  if (ok && source != PH_PARK_SUMMARY)
    for (unsigned i = 0; i < HASH_SIZE; i++) {
      entry_t *e = &b.index[i];
      if (!e->ref[0])
        continue;
      ph_park_t p = {.role = e->role,
                     .contacts = e->count,
                     .first = e->first,
                     .last = e->last,
                     .head = e->head,
                     .contacts_known = true};
      text(p.reference, 20, e->ref);
      uint8_t wire[PARK_BYTES];
      park_encode(&p, wire);
      if (fseek(f, HEADER + (long)e->ordinal * PARK_BYTES, SEEK_SET) ||
          fwrite(wire, 1, PARK_BYTES, f) != PARK_BYTES) {
        ok = false;
        break;
      }
      cooperate(i);
    }
  if (ok && source == PH_LOCAL_ADIF && !report->accepted) {
    ok = false;
    text(
        error, n,
        "No structured park QSOs for this operator; previous history retained");
  }
  if (ok && source == PH_QRZ && report->parsed &&
      report->foreign == report->parsed) {
    ok = false;
    text(error, n,
         "QRZ records belong to another station; check Ham Station/selected "
         "QRZ logbook");
  }
  report->relations = b.relations;
  report->parks = b.parks;
  free(b.index);
  free(b.keys);
  free(b.qso_keys);
  uint32_t length =
      HEADER + PH_MAX_PARKS * PARK_BYTES + b.relations * REL_BYTES;
  uint8_t h[HEADER] = {0};
  memcpy(h, "MCPH1", 5);
  put32(h + 8, 1);
  put32(h + 12, get32(old + 12) + 1);
  text((char *)h + 16, 20, station);
  h[36] = source;
  h[37] = source == PH_QRZ ? (!merge ? 1 : old[37]) : 0;
  put32(h + 40, b.parks);
  put32(h + 44, b.relations);
  put64(h + 48, now);
  put32(h + 60, length);
  put32(h + 68, report->parsed);
  put32(h + 72, report->foreign);
  put32(h + 76, report->unattributed);
  for (unsigned role = 0; role < 3; role++)
    put32(h + 80 + role * 4, b.counts[role]);
  if (ok) {
    fflush(f);
    fseek(f, HEADER, SEEK_SET);
    uint8_t block[1024];
    uint32_t crc = ~0U;
    remain = length - HEADER;
    while (remain) {
      unsigned count = remain < sizeof(block) ? remain : sizeof(block);
      if (fread(block, 1, count, f) != count) {
        ok = false;
        break;
      }
      crc = crc_add(crc, block, count);
      remain -= count;
      cooperate(remain / 1024);
    }
    put32(h + 64, crc ^ ~0U);
    put32(h + 92, crc_add(~0U, h, 92) ^ ~0U);
    if (fseek(f, 0, SEEK_SET) || fwrite(h, 1, HEADER, f) != HEADER ||
        fflush(f) || fsync(fileno(f)))
      ok = false;
  }
  if (fclose(f))
    ok = false;
  if (ok) {
    FILE *check = fopen(temporary, "rb");
    ok = check && validate(check, station, source, h);
    if (check)
      fclose(check);
  }
  if (ok) { /* Replace only inactive slot; previous validated generation
               survives power loss. */
    remove(filename);
    ok = rename(temporary, filename) == 0;
  }
  if (!ok)
    remove(temporary);
  else
    snprintf(error, n,
             "Imported %u parks / %u park relations; local records are not "
             "POTA credit",
             b.parks, b.relations);
  return ok;
}
bool ph_import(const char *dir, const char *station, ph_source_t source,
               FILE *input, int64_t now, ph_import_report_t *report,
               char *error, size_t n) {
  return import_common(dir, station, source, input, now, report, error, n,
                       false);
}
bool ph_merge_qrz(const char *dir, const char *station, FILE *input,
                  int64_t now, ph_import_report_t *report, char *error,
                  size_t n) {
  return import_common(dir, station, PH_QRZ, input, now, report, error, n,
                       true);
}
bool ph_qrz_backfilled(const char *dir, const char *station) {
  uint8_t h[HEADER];
  FILE *f = open_latest(dir, station, PH_QRZ, h, NULL);
  if (!f)
    return false;
  bool ready = h[37] == 1;
  fclose(f);
  return ready;
}
bool ph_metadata_next_missing(const char *dir, const char *station,
                              unsigned *cursor, char reference[PH_REF],
                              int64_t now) {
  uint8_t h[HEADER];
  FILE *f = open_latest(dir, station, PH_QRZ, h, NULL);
  if (!f)
    return false;
  unsigned count = get32(h + 40);
  bool found = false;
  for (unsigned scanned = 0; count && scanned < 32; scanned++) {
    if (*cursor >= count)
      *cursor = 0;
    uint8_t bytes[PARK_BYTES];
    ph_park_t park;
    if (fseek(f, HEADER + (long)(*cursor) * PARK_BYTES, SEEK_SET) ||
        fread(bytes, 1, PARK_BYTES, f) != PARK_BYTES ||
        !park_decode(bytes, &park))
      break;
    (*cursor)++;
    int64_t stamp;
    ph_park_t metadata;
    if (!ph_metadata_get(dir, park.reference, &metadata, &stamp) ||
        now < stamp || now - stamp >= 30LL * 86400) {
      text(reference, PH_REF, park.reference);
      found = true;
      break;
    }
    if (*cursor >= count) {
      *cursor = 0;
      break;
    }
    cooperate(scanned);
  }
  fclose(f);
  return found;
}
static bool contains(const char *s, const char *q) {
  if (!*q)
    return true;
  for (; *s; s++)
    if (!strncasecmp(s, q, strlen(q)))
      return true;
  return false;
}
static int compare(const ph_park_t *a, const ph_park_t *b, ph_sort_t sort) {
  int d = 0;
  if (sort == PH_LAST)
    d = (b->last > a->last) - (b->last < a->last);
  else if (sort == PH_CONTACTS) {
    d = (b->contacts_known > a->contacts_known) -
        (b->contacts_known < a->contacts_known);
    if (!d)
      d = (b->contacts > a->contacts) - (b->contacts < a->contacts);
  } else if (sort == PH_NAME)
    d = strcasecmp(a->name[0] ? a->name : a->reference,
                   b->name[0] ? b->name : b->reference);
  if (!d)
    d = strcmp(a->reference, b->reference);
  if (!d)
    d = (a->role > b->role) - (a->role < b->role);
  return d;
}
static bool read_park(FILE *f, unsigned i, ph_park_t *p) {
  uint8_t b[PARK_BYTES];
  return !fseek(f, HEADER + (long)i * PARK_BYTES, SEEK_SET) &&
         fread(b, 1, PARK_BYTES, f) == PARK_BYTES && park_decode(b, p);
}
typedef struct {
  char ref[20];
  unsigned ordinal;
} metadata_key_t;
static FILE *metadata_open(const char *dir, const ph_query_t *q,
                           metadata_key_t **index) {
  *index = NULL;
  if (q->source == PH_PARK_SUMMARY)
    return NULL;
  uint8_t h[HEADER];
  FILE *f = open_latest(dir, q->station, PH_PARK_SUMMARY, h, NULL);
  if (!f)
    return NULL;
  metadata_key_t *keys = alloc(HASH_SIZE, sizeof(*keys));
  if (!keys) {
    fclose(f);
    return NULL;
  }
  for (unsigned i = 0; i < get32(h + 40); i++) {
    ph_park_t p;
    if (!read_park(f, i, &p)) {
      free(keys);
      fclose(f);
      return NULL;
    }
    unsigned n = hash(p.reference, strlen(p.reference)) & (HASH_SIZE - 1);
    while (keys[n].ref[0] && strcmp(keys[n].ref, p.reference))
      n = (n + 1) & (HASH_SIZE - 1);
    if (!keys[n].ref[0]) {
      text(keys[n].ref, 20, p.reference);
      keys[n].ordinal = i;
    }
    cooperate(i);
  }
  *index = keys;
  return f;
}
static void enrich(const char *dir, FILE *f, const metadata_key_t *keys,
                   ph_park_t *p) {
  ph_park_t public_meta;
  if (ph_metadata_get(dir, p->reference, &public_meta, NULL)) {
    text(p->name, sizeof(p->name), public_meta.name);
    text(p->region, sizeof(p->region), public_meta.region);
    p->coordinates = public_meta.coordinates;
    p->latitude = public_meta.latitude;
    p->longitude = public_meta.longitude;
  }
  if (!f || !keys)
    return;
  unsigned n = hash(p->reference, strlen(p->reference)) & (HASH_SIZE - 1);
  while (keys[n].ref[0] && strcmp(keys[n].ref, p->reference))
    n = (n + 1) & (HASH_SIZE - 1);
  if (!keys[n].ref[0])
    return;
  ph_park_t m;
  if (!read_park(f, keys[n].ordinal, &m))
    return; /* Metadata is not a credit/count/date source. */
  text(p->name, sizeof(p->name), m.name);
  text(p->region, sizeof(p->region), m.region);
  p->coordinates = m.coordinates;
  p->latitude = m.latitude;
  p->longitude = m.longitude;
}
static bool query_once(const char *dir, const ph_query_t *q, ph_view_t *v) {
  memset(v, 0, sizeof(*v));
  text(v->station, 20, q->station);
  v->source = q->source;
  v->metric = q->metric;
  v->summary_only = q->source == PH_PARK_SUMMARY;
  v->partial = true;
  v->page = q->page;
  v->contact_page = q->contact_page;
  uint8_t h[HEADER];
  FILE *f = open_latest(dir, q->station, q->source, h, NULL);
  if (!f) {
    text(v->message, sizeof(v->message),
         "No valid history loaded. Import structured ADIF or a park-summary "
         "file from SD.");
    return false;
  }
  metadata_key_t *metadata = NULL;
  FILE *metadata_file = metadata_open(dir, q, &metadata);
  v->loaded = true;
  v->imported_at = (int64_t)get64(h + 48);
  v->relations = get32(h + 44);
  v->contacts_known = true;
  v->regions_known = true;
  /* Only compact ordinal/sort keys are retained; six decoded widgets/rows per
   * page. */
  typedef struct {
    uint32_t ordinal, last, count;
    uint8_t known, role;
    char ref[20], name[96];
  } query_key_t;
  unsigned total = get32(h + 40);
  query_key_t *keys = alloc(total ? total : 1, sizeof(*keys));
  char (*regions)[48] = alloc(128, 48);
  metadata_key_t *role_seen = NULL;
  if (!keys || !regions) {
    text(v->message, sizeof(v->message), "External memory busy; retry history");
    v->failed = true;
    goto done;
  }
  role_seen = q->role == PH_BOTH ? alloc(HASH_SIZE, sizeof(*role_seen)) : NULL;
  if (q->role == PH_BOTH && !role_seen) {
    v->failed = true;
    goto done;
  }
  unsigned nkeys = 0, nregions = 0;
  for (unsigned i = 0; i < total; i++) {
    ph_park_t p;
    if (!read_park(f, i, &p)) {
      v->failed = true;
      break;
    }
    enrich(dir, metadata_file, metadata, &p);
    if (q->role != PH_BOTH && q->role != p.role)
      continue;
    if ((q->geography == 1 && strncmp(p.reference, "US-", 3)) ||
        (q->geography == 2 &&
         (!strncmp(p.reference, "US-", 3) || !strncmp(p.reference, "K-", 2))))
      continue;
    if (role_seen) {
      unsigned at = hash(p.reference, strlen(p.reference)) & (HASH_SIZE - 1);
      while (role_seen[at].ref[0] && strcmp(role_seen[at].ref, p.reference))
        at = (at + 1) & (HASH_SIZE - 1);
      if (!role_seen[at].ref[0]) {
        text(role_seen[at].ref, 20, p.reference);
        v->parks++;
      }
    } else
      v->parks++;
    if (p.contacts_known) {
      if (UINT_MAX - v->park_contacts < p.contacts)
        v->contacts_known = false;
      else
        v->park_contacts += p.contacts;
    }
    if (!p.region[0])
      v->regions_known = false;
    else {
      unsigned j = 0;
      while (j < nregions && strcmp(regions[j], p.region))
        j++;
      if (j == nregions && nregions < 128)
        text(regions[nregions++], 48, p.region);
      else if (j == nregions)
        v->regions_known = false;
    }
    if (v->summary_only) {
      if (p.contacts_known) {
        if (UINT_MAX - v->contacts < p.contacts)
          v->contacts_known = false;
        else
          v->contacts += p.contacts;
      } else
        v->contacts_known = false;
    }

    if (q->region[0] && strcmp(q->region, p.region))
      continue;
    if (!contains(p.reference, q->search) && !contains(p.name, q->search))
      continue;
    query_key_t *key = &keys[nkeys++];
    key->ordinal = i;
    key->last = p.last;
    key->count = p.contacts;
    key->known = p.contacts_known;
    key->role = p.role;
    text(key->ref, 20, p.reference);
    text(key->name, 96, p.name);
    if (q->selected[0] && q->selected_role == p.role &&
        !strcmp(q->selected, p.reference)) {
      v->selected = p;
      v->has_selected = true;
    }
    cooperate(i);
  }
  if (!v->summary_only)
    v->contacts = q->geography
                      ? v->park_contacts
                      : get32(h + 80 + (q->role == PH_BOTH ? 2 : q->role) * 4);
  v->regions = nregions;
  v->matched = nkeys;
  text(v->region_options, sizeof(v->region_options), "All regions");
  for (unsigned i = 0; i < nregions; i++)
    if (strlen(v->region_options) + strlen(regions[i]) + 2 <
        sizeof(v->region_options)) {
      strcat(v->region_options, "\n");
      strcat(v->region_options, regions[i]);
    }
  /* Stable bounded bottom-up mergesort of compact query keys; no global
   * comparator state. */
  query_key_t *temp = alloc(nkeys ? nkeys : 1, sizeof(*temp));
  if (!temp) {
    v->failed = true;
    goto done;
  }
  for (unsigned width = 1; width < nkeys; width *= 2) {
    for (unsigned base = 0; base < nkeys; base += width * 2) {
      unsigned a = base, b = base + width < nkeys ? base + width : nkeys,
               ae = b, be = base + width * 2 < nkeys ? base + width * 2 : nkeys,
               t = base;
      while (a < ae || b < be) {
        bool left = b == be;
        if (a < ae && b < be) {
          ph_park_t x = {.last = keys[a].last,
                         .contacts = keys[a].count,
                         .contacts_known = keys[a].known,
                         .role = keys[a].role},
                    y = {.last = keys[b].last,
                         .contacts = keys[b].count,
                         .contacts_known = keys[b].known,
                         .role = keys[b].role};
          text(x.name, 96, keys[a].name);
          text(y.name, 96, keys[b].name);
          text(x.reference, 20, keys[a].ref);
          text(y.reference, 20, keys[b].ref);
          left = compare(&x, &y, q->sort) <= 0;
        }
        temp[t++] = keys[left ? a++ : b++];
      }
    }
    memcpy(keys, temp, nkeys * sizeof(*keys));
    cooperate(width);
  }
  free(temp);
  if (nkeys && v->page > (nkeys - 1) / PH_PAGE)
    v->page = (nkeys - 1) / PH_PAGE;
  for (unsigned i = v->page * PH_PAGE; i < nkeys && v->row_count < PH_PAGE; i++)
    if (read_park(f, keys[i].ordinal, &v->rows[v->row_count])) {
      enrich(dir, metadata_file, metadata, &v->rows[v->row_count]);
      v->row_count++;
    }
  if (!v->has_selected && v->row_count) {
    v->selected = v->rows[0];
    v->has_selected = true;
  }
  if (v->has_selected && !v->summary_only) {
    typedef struct {
      unsigned offset, date, time;
      uint64_t id;
    } contact_key_t;
    contact_key_t *order =
        alloc(v->selected.contacts ? v->selected.contacts : 1, sizeof(*order));
    if (!order) {
      v->failed = true;
      goto done;
    }
    unsigned count = 0;
    uint32_t r = v->selected.head;
    for (unsigned pos = 0; r != NONE && pos < v->selected.contacts; pos++) {
      uint8_t wire[REL_BYTES];
      ph_contact_t record;
      if (r >= v->relations ||
          fseek(f,
                HEADER + (long)PH_MAX_PARKS * PARK_BYTES + (long)r * REL_BYTES,
                SEEK_SET) ||
          fread(wire, 1, REL_BYTES, f) != REL_BYTES ||
          !contact_decode(wire, &record)) {
        v->failed = true;
        break;
      }
      if ((!q->band[0] || !strcasecmp(q->band, record.band)) &&
          (!q->mode[0] || !strcasecmp(q->mode, record.mode))) {
        order[count++] =
            (contact_key_t){r, record.date, record.time, record.id};
      }
      r = get32(wire);
      cooperate(pos);
    }
    /* Sort a compact offset index, never a decoded lifetime QSO array. */
    for (unsigned gap = count / 2; gap; gap /= 2)
      for (unsigned i = gap; i < count; i++) {
        contact_key_t x = order[i];
        unsigned j = i;
        while (j >= gap) {
          contact_key_t y = order[j - gap];
          bool before =
              x.date > y.date ||
              (x.date == y.date &&
               (x.time > y.time || (x.time == y.time && x.id > y.id)));
          if (!before)
            break;
          order[j] = y;
          j -= gap;
        }
        order[j] = x;
        cooperate(i);
      }
    v->contact_total = count;
    if (count && v->contact_page > (count - 1) / PH_CONTACT_PAGE)
      v->contact_page = (count - 1) / PH_CONTACT_PAGE;
    for (unsigned i = v->contact_page * PH_CONTACT_PAGE;
         i < count && v->contact_count < PH_CONTACT_PAGE; i++) {
      uint8_t wire[REL_BYTES];
      if (fseek(f,
                HEADER + (long)PH_MAX_PARKS * PARK_BYTES +
                    (long)order[i].offset * REL_BYTES,
                SEEK_SET) ||
          fread(wire, 1, REL_BYTES, f) != REL_BYTES ||
          !contact_decode(wire, &v->contacts_page[v->contact_count])) {
        v->failed = true;
        break;
      }
      v->contact_count++;
    }
    free(order);
  }

  if (!v->failed)
    snprintf(v->message, sizeof(v->message),
             "%s / partial history / %u loaded parks",
             v->summary_only ? "User park summaries (not verified credits)"
             : q->source == PH_QRZ
                 ? "QRZ-linked records (not official POTA credit)"
                 : "Local ADIF (not official POTA credit)",
             v->parks);
done:
  free(role_seen);
  if (v->failed) {
    validated[q->source * 2].valid = false;
    validated[q->source * 2 + 1].valid = false;
  }
  if (metadata_file)
    fclose(metadata_file);
  free(metadata);
  free(keys);
  free(regions);
  fclose(f);
  if (v->failed)
    text(v->message, sizeof(v->message),
         "History read/index failure; previous files retained");
  return !v->failed;
}
bool ph_query(const char *dir, const ph_query_t *q, ph_view_t *v) {
  if ((unsigned)q->source > PH_QRZ || (unsigned)q->role > PH_BOTH ||
      (unsigned)q->sort > PH_CONTACTS) {
    memset(v, 0, sizeof(*v));
    v->failed = true;
    text(v->message, sizeof(v->message), "Invalid history query");
    return false;
  }
  if (query_once(dir, q, v))
    return true;
  /* One bounded recovery pass revalidates both generations after a read CRC
   * failure. */
  if (v->loaded && v->failed)
    return query_once(dir, q, v);
  return false;
}
const char *ph_metric_title(unsigned m) {
  static const char *names[] = {
      "AWARDS EARNED",          "HONORS / ENDORSEMENTS",
      "HUNTER CONTACTS",        "HUNTER DENSITY",
      "SUCCESSFUL ACTIVATIONS", "ACTIVATOR CONTACTS",
      "TOTAL CONTACTS",         "HUNTER DX",
      "ACTIVATOR DX",           "PARKS HUNTED",
      "PARKS ACTIVATED"};
  return names[m < 11 ? m : 9];
}
const char *ph_metric_help(unsigned m) {
  static const char *help[] = {
      "Issued award names, grant dates and endorsements come directly from the "
      "POTA public profile, with its list completeness preserved. No award is "
      "inferred from QRZ contacts.",
      "POTA-issued endorsements are grouped by their parent award. Select an "
      "award to see its band, mode or seasonal endorsements and last "
      "endorsement "
      "date. Certificate files are not supplied by this source.",
      "These are contacts with structured contacted-park references. Local "
      "ADIF history is not the activator-submitted POTA credit ledger.",
      "Contacts per represented park use this dataset alone. Multi-park "
      "contacts are relations; the loaded unique contact total is separately "
      "deduplicated.",
      "POTA public recent activation records are shown by default, with "
      "reported "
      "dates and mode totals. This recent list may not cover the full lifetime "
      "record. Individual QSOs are not supplied. QRZ own-park evidence remains "
      "a separate source.",
      "Own operating parks come from MY_POTA_REF or MY_SIG=POTA with "
      "MY_SIG_INFO; contacted parks are kept separate.",
      "The overview preserves the POTA aggregate. This explorer deduplicates "
      "available local QSOs across roles; these independent totals need not "
      "agree.",
      "Official POTA account count of DX entities containing parks you have "
      "hunted. "
      "The home entity is included. Connect POTA Account in Settings; this is "
      "not inferred from QRZ callsigns or partial park attribution.",
      "Official POTA account count of DX entities containing parks you have "
      "activated. "
      "The home entity is included. DX entities follow POTA's entity "
      "definitions, "
      "rather than a simple US/outside-US or political-country split.",
      "Official hunted parks come from the signed-in POTA account, independently "
      "of QRZ coverage. Map points are verified park locations; unavailable "
      "coordinates are counted separately. This page shows official summaries "
      "only; it does not link to individual contacts.",
      "Official activated parks come from your signed-in POTA account and "
      "require completed activation credit. Park locations and QSO-credit "
      "totals are summaries; individual contact drilldowns are not shown."};
  return help[m < 11 ? m : 9];
}

/* Count distinct hunted references from a validated sidecar, without decoding
 * the lifetime QSO relation table or doing metadata/network work. */
bool ph_hunted_counts(const char *dir, const char *station,
                      const pota_catalogue_t *cat, unsigned *us,
                      unsigned *outside, unsigned *unmatched) {
  *us = *outside = *unmatched = 0;
  uint8_t header[HEADER];
  FILE *f = open_latest(dir, station, PH_QRZ, header, NULL);
  if (!f)
    return false;
  bool ok = true;
  unsigned count = get32(header + 40);
  for (unsigned i = 0; i < count; i++) {
    ph_park_t p;
    if (!read_park(f, i, &p)) {
      ok = false;
      break;
    }
    if (p.role != PH_HUNTED)
      continue;
    if (!strncmp(p.reference, "US-", 3))
      (*us)++;
    else {
      bool known = false;
      const char *dash = strchr(p.reference, '-');
      size_t n = dash ? (size_t)(dash - p.reference) : 0;
      if (cat)
        for (unsigned k = 0; k < cat->count; k++)
          if (strlen(cat->prefixes[k]) == n &&
              !strncmp(cat->prefixes[k], p.reference, n)) {
            known = true;
            break;
          }
      if (known)
        (*outside)++;
      else
        (*unmatched)++;
    }
    cooperate(i);
  }
  fclose(f);
  return ok;
}

/* Shared by DX explorer: exact official-park membership, QRZ source only. */
typedef struct {
  unsigned offset, park_count, date, time;
  uint64_t id;
  char park[PH_REF];
} linked_key_t;
static int linked_ref_compare(const void *a, const void *b) {
  return strcmp(a, b);
}
static int linked_newest(const void *a, const void *b) {
  const linked_key_t *x = a, *y = b;
  if (x->date != y->date)
    return x->date > y->date ? -1 : 1;
  if (x->time != y->time)
    return x->time > y->time ? -1 : 1;
  return x->id > y->id ? -1 : x->id < y->id ? 1 : 0;
}
bool ph_linked_contacts(const char *dir, const char *station, ph_role_t role,
                        const char (*refs)[PH_REF], unsigned nrefs,
                        unsigned page, ph_linked_page_t *out) {
  if (!out)
    return false;
  memset(out, 0, sizeof(*out));
  char call[20];
  if (!ph_station(station, call) || strcmp(call, station) ||
      (unsigned)role > PH_ACTIVATED || nrefs > PH_MAX_PARKS || (!refs && nrefs))
    return false;
  for (unsigned i = 0; i < nrefs; i++)
    if (!memchr(refs[i], 0, PH_REF) || (i && strcmp(refs[i - 1], refs[i]) >= 0))
      return false;
  uint8_t h[HEADER];
  FILE *f = open_latest(dir, station, PH_QRZ, h, NULL);
  if (!f)
    return false;
  unsigned relations = get32(h + 44), parks = get32(h + 40), cap = 2;
  while (cap < relations * 2U)
    cap *= 2;
  linked_key_t *keys = alloc(relations ? relations : 1, sizeof(*keys));
  unsigned *seen = alloc(cap, sizeof(*seen));
  unsigned count = 0;
  bool ok = keys && seen;
  for (unsigned i = 0; ok && i < parks; i++) {
    ph_park_t p;
    if (!read_park(f, i, &p)) {
      ok = false;
      break;
    }
    if (p.role != role || !nrefs ||
        !bsearch(p.reference, refs, nrefs, PH_REF, linked_ref_compare))
      continue;
    unsigned r = p.head, pos = 0;
    for (; r != NONE && pos < p.contacts; pos++) {
      uint8_t wire[REL_BYTES];
      ph_contact_t q;
      if (r >= relations ||
          fseek(f,
                HEADER + (long)PH_MAX_PARKS * PARK_BYTES + (long)r * REL_BYTES,
                SEEK_SET) ||
          fread(wire, 1, REL_BYTES, f) != REL_BYTES ||
          !contact_decode(wire, &q)) {
        ok = false;
        break;
      }
      unsigned slot = (unsigned)(q.id ^ (q.id >> 32)) & (cap - 1);
      while (seen[slot] && keys[seen[slot] - 1].id != q.id)
        slot = (slot + 1) & (cap - 1);
      if (!seen[slot]) {
        if (count >= relations) {
          ok = false;
          break;
        }
        linked_key_t *k = &keys[count];
        k->offset = r;
        k->id = q.id;
        k->date = q.date;
        k->time = q.time;
        k->park_count = 1;
        text(k->park, PH_REF, p.reference);
        seen[slot] = ++count;
      } else {
        linked_key_t *k = &keys[seen[slot] - 1];
        if (k->date != q.date || k->time != q.time) {
          ok = false;
          break;
        }
        k->park_count++;
      }
      r = get32(wire);
      cooperate(pos);
    }
    if (r != NONE || pos != p.contacts)
      ok = false;
    cooperate(i);
  }
  if (ok) {
    qsort(keys, count, sizeof(*keys), linked_newest);
    out->available = true;
    out->total = count;
    out->page = count && page > (count - 1) / PH_LINKED_PAGE
                    ? (count - 1) / PH_LINKED_PAGE
                    : page;
    if (!count)
      out->page = 0;
    for (unsigned i = out->page * PH_LINKED_PAGE;
         i < count && out->rows < PH_LINKED_PAGE; i++) {
      uint8_t wire[REL_BYTES];
      ph_linked_contact_t *row = &out->row[out->rows];
      if (fseek(f,
                HEADER + (long)PH_MAX_PARKS * PARK_BYTES +
                    (long)keys[i].offset * REL_BYTES,
                SEEK_SET) ||
          fread(wire, 1, REL_BYTES, f) != REL_BYTES ||
          !contact_decode(wire, &row->qso)) {
        ok = false;
        break;
      }
      text(row->park, PH_REF, keys[i].park);
      row->park_count = keys[i].park_count;
      out->rows++;
    }
  }
  free(keys);
  free(seen);
  fclose(f);
  if (!ok) {
    memset(out, 0, sizeof(*out));
    out->failed = true;
  }
  return ok;
}
