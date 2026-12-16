#include "pota_public_activity.h"
#include "cJSON.h"
#include "pota_park_metadata.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define MAX_ACTIVITY 64
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define allocate(n, s)                                                         \
  heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define allocate(n, s) calloc(n, s)
#endif
static const char *string(const cJSON *j, const char *key) {
  const cJSON *x = cJSON_GetObjectItemCaseSensitive(j, key);
  return cJSON_IsString(x) ? x->valuestring : "";
}
static bool number(const cJSON *j, const char *key, unsigned *out) {
  const cJSON *x = cJSON_GetObjectItemCaseSensitive(j, key);
  if (!cJSON_IsNumber(x) || !isfinite(x->valuedouble) || x->valuedouble < 0 ||
      x->valuedouble > 100000000 || floor(x->valuedouble) != x->valuedouble)
    return false;
  *out = x->valuedouble;
  return true;
}
static bool date(const char *s, unsigned *out) {
  if (strlen(s) != 10 || s[4] != '-' || s[7] != '-')
    return false;
  char bytes[9];
  unsigned k = 0;
  for (unsigned i = 0; i < 10; i++)
    if (i != 4 && i != 7) {
      if (!isdigit((unsigned char)s[i]))
        return false;
      bytes[k++] = s[i];
    }
  bytes[8] = 0;
  unsigned d = strtoul(bytes, NULL, 10), y = d / 10000, m = d / 100 % 100,
           day = d % 100;
  static const unsigned days[] = {31, 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
  if (y < 1900 || y > 2199 || m < 1 || m > 12 || day < 1 ||
      day > days[m - 1] + (m == 2 && !(y % 4) && (y % 100 || !(y % 400))))
    return false;
  *out = d;
  return true;
}
static bool contains(const char *s, const char *q) {
  if (!q[0])
    return true;
  for (; *s; s++)
    if (!strncasecmp(s, q, strlen(q)))
      return true;
  return false;
}
typedef struct {
  ph_park_t park;
  unsigned modes[3];
  bool modes_known;
} activity_t;
static int compare(const activity_t *a, const activity_t *b, ph_sort_t order) {
  int d = 0;
  if (order == PH_LAST)
    d = (b->park.last > a->park.last) - (b->park.last < a->park.last);
  else if (order == PH_CONTACTS)
    d = (b->park.contacts > a->park.contacts) -
        (b->park.contacts < a->park.contacts);
  else if (order == PH_NAME)
    d = strcasecmp(a->park.name, b->park.name);
  if (!d)
    d = strcmp(a->park.reference, b->park.reference);
  if (!d)
    d = (b->park.last > a->park.last) - (b->park.last < a->park.last);
  return d;
}
/* Awards are provider-issued records, separate from park/QSO evidence. */
static bool award_date(const char *s, unsigned *out) {
  if (!s[0]) {
    *out = 0;
    return true;
  }
  char day[11];
  if (strlen(s) < 10)
    return false;
  memcpy(day, s, 10);
  day[10] = 0;
  return date(day, out);
}
static bool awards_parse(const cJSON *root, const ph_query_t *q, ph_view_t *v) {
  const cJSON *array = cJSON_GetObjectItemCaseSensitive(root, "awards"),
              *stats = cJSON_GetObjectItemCaseSensitive(root, "stats");
  if (!cJSON_IsArray(array))
    goto invalid;
  bool known_awards = number(stats, "awards", &v->award_total),
       known_endorsements =
           number(stats, "endorsements", &v->endorsement_total);
  unsigned loaded = 0, endorsements = 0, matched = 0;
  const cJSON *r;
  bool selected = false;
  cJSON_ArrayForEach(r, array) {
    if (loaded >= 256) {
      v->partial = true;
      break;
    }
    ph_award_t row = {.id = loaded + 1};
    const char *name = string(r, "name");
    if (!name[0] || strlen(name) >= sizeof(row.name) ||
        !award_date(string(r, "granted"), &row.granted) ||
        !award_date(string(r, "lastEndorsed"), &row.last_endorsed))
      goto invalid;
    snprintf(row.name, sizeof(row.name), "%s", name);
    const cJSON *items = cJSON_GetObjectItemCaseSensitive(r, "endorsements"),
                *e;
    if (!cJSON_IsArray(items))
      goto invalid;
    cJSON_ArrayForEach(e, items) {
      if (!cJSON_IsString(e) || !e->valuestring[0] ||
          strlen(e->valuestring) > 96)
        goto invalid;
      row.endorsement_count++;
      if (endorsements == UINT_MAX)
        goto invalid;
      endorsements++;
      if (strlen(row.endorsements) + strlen(e->valuestring) + 3 <
          sizeof(row.endorsements)) {
        if (row.endorsements[0])
          strcat(row.endorsements, " / ");
        strcat(row.endorsements, e->valuestring);
      } else
        row.truncated = true;
    }
    loaded++;
    if (q->metric == 1 && !row.endorsement_count)
      continue;
    if (!contains(row.name, q->search) &&
        !contains(row.endorsements, q->search))
      continue;
    if (matched >= q->page * PH_PAGE && v->award_rows < PH_PAGE)
      v->awards[v->award_rows++] = row;
    if (row.id == q->selected_award) {
      v->selected_award = row;
      selected = true;
    }
    matched++;
  }
  if (!selected && v->award_rows) {
    v->selected_award = v->awards[0];
    selected = true;
  }
  v->award_selected = selected;
  v->matched = matched;
  v->page = q->page;
  if (!v->award_rows && matched && q->page) {
    ph_query_t first = *q;
    first.page = 0;
    return awards_parse(root, &first, v);
  }
  v->partial |= !known_awards || !known_endorsements ||
                loaded != v->award_total ||
                endorsements != v->endorsement_total;
  v->loaded = true;
  snprintf(v->message, sizeof(v->message),
           "POTA-issued records / %u awards / %u endorsements%s", loaded,
           endorsements, v->partial ? " / incomplete list" : "");
  return true;
invalid:
  v->failed = true;
  snprintf(v->message, sizeof(v->message),
           "POTA award records unavailable or failed validation");
  return false;
}
bool ph_public_activity_parse(const char *directory, const ph_query_t *q,
                              const char *json, ph_view_t *v) {
  memset(v, 0, sizeof(*v));
  v->source = PH_POTA_PROFILE;
  v->metric = q->metric;
  v->summary_only = true;
  v->contacts_known = v->regions_known = true;
  snprintf(v->station, 20, "%s", q->station);
  cJSON *root = cJSON_ParseWithOpts(json, NULL, true);
  char station[20];
  bool ok = root && ph_station(string(root, "callsign"), station) &&
            !strcmp(station, q->station);
  if (q->metric < 2) {
    bool valid = ok && awards_parse(root, q, v);
    if (!ok) {
      v->failed = true;
      snprintf(v->message, sizeof(v->message),
               "POTA award response belongs to another operator");
    }
    cJSON_Delete(root);
    return valid;
  }
  const cJSON *recent =
                  cJSON_GetObjectItemCaseSensitive(root, "recent_activity"),
              *array = cJSON_GetObjectItemCaseSensitive(recent, "activations");
  if (!ok || !cJSON_IsArray(array)) {
    cJSON_Delete(root);
    v->failed = true;
    snprintf(v->message, sizeof(v->message),
             "POTA public activation records unavailable or wrong operator");
    return false;
  }
  const cJSON *stats = cJSON_GetObjectItemCaseSensitive(root, "stats"),
              *activator = cJSON_GetObjectItemCaseSensitive(stats, "activator");
  v->official_total_known =
      number(activator, "activations", &v->official_total);
  activity_t *rows = allocate(MAX_ACTIVITY, sizeof(*rows));
  char (*regions)[48] = allocate(MAX_ACTIVITY, 48);
  if (!rows || !regions) {
    free(rows);
    free(regions);
    cJSON_Delete(root);
    v->failed = true;
    return false;
  }
  unsigned count = 0, nregions = 0;
  const cJSON *j;
  cJSON_ArrayForEach(j, array) {
    if (count >= MAX_ACTIVITY) {
      v->partial = true;
      break;
    }
    activity_t row = {0};
    ph_park_t *p = &row.park;
    p->role = PH_ACTIVATED;
    p->head = UINT32_MAX;
    if (!ph_reference(string(j, "reference"), p->reference) ||
        !date(string(j, "date"), &p->last) ||
        strlen(string(j, "park")) >= sizeof(p->name) ||
        strlen(string(j, "location")) >= sizeof(p->region)) {
      ok = false;
      break;
    }
    p->first = p->last;
    snprintf(p->name, sizeof(p->name), "%s", string(j, "park"));
    snprintf(p->region, sizeof(p->region), "%s", string(j, "location"));
    p->contacts_known = number(j, "total", &p->contacts);
    row.modes_known = number(j, "cw", row.modes) &&
                      number(j, "data", row.modes + 1) &&
                      number(j, "phone", row.modes + 2);
    ph_park_t metadata;
    if (ph_metadata_get(directory, p->reference, &metadata, NULL)) {
      snprintf(p->name, 96, "%s", metadata.name);
      snprintf(p->region, 48, "%s", metadata.region);
      p->coordinates = metadata.coordinates;
      p->latitude = metadata.latitude;
      p->longitude = metadata.longitude;
    }
    /* Public recent rows are source records, not inferred local sessions.
     * Deduplicate exact date/ref/location only. */
    bool duplicate = false;
    for (unsigned i = 0; i < count; i++)
      if (rows[i].park.last == p->last &&
          !strcmp(rows[i].park.reference, p->reference) &&
          !strcmp(rows[i].park.region, p->region)) {
        duplicate = true;
        break;
      }
    if (duplicate)
      continue;
    rows[count++] = row;
  }
  if (!ok) {
    snprintf(v->message, sizeof(v->message),
             "POTA activation response failed validation; saved data retained");
    v->failed = true;
    goto done;
  }
  v->activity_count = count;
  v->partial =
      v->partial || !v->official_total_known || v->official_total != count;
  for (unsigned i = 0; i < count; i++) {
    ph_park_t *p = &rows[i].park;
    bool distinct = true;
    for (unsigned n = 0; n < i; n++)
      if (!strcmp(rows[n].park.reference, p->reference)) {
        distinct = false;
        break;
      }
    if (distinct)
      v->parks++;
    if (p->contacts_known && UINT_MAX - v->contacts >= p->contacts)
      v->contacts += p->contacts;
    else
      v->contacts_known = false;
    if (!p->region[0])
      v->regions_known = false;
    else {
      unsigned n = 0;
      while (n < nregions && strcmp(regions[n], p->region))
        n++;
      if (n == nregions)
        snprintf(regions[nregions++], 48, "%s", p->region);
    }
  }
  v->regions = nregions;
  snprintf(v->region_options, sizeof(v->region_options), "All regions");
  for (unsigned n = 0; n < nregions; n++)
    if (strlen(v->region_options) + strlen(regions[n]) + 2 <
        sizeof(v->region_options)) {
      strcat(v->region_options, "\n");
      strcat(v->region_options, regions[n]);
    }
  if (q->metric == 10) {
    unsigned grouped = 0;
    for (unsigned i = 0; i < count; i++) {
      unsigned n = 0;
      while (n < grouped &&
             strcmp(rows[n].park.reference, rows[i].park.reference))
        n++;
      if (n == grouped) {
        if (i != grouped)
          rows[grouped] = rows[i];
        grouped++;
      } else {
        activity_t *to = &rows[n], *from = &rows[i];
        if (from->park.first < to->park.first)
          to->park.first = from->park.first;
        if (from->park.last > to->park.last)
          to->park.last = from->park.last;
        to->park.contacts_known =
            to->park.contacts_known && from->park.contacts_known;
        if (to->park.contacts_known &&
            UINT_MAX - to->park.contacts >= from->park.contacts)
          to->park.contacts += from->park.contacts;
        else
          to->park.contacts_known = false;
        for (unsigned k = 0; k < 3; k++) {
          if (UINT_MAX - to->modes[k] < from->modes[k])
            to->modes_known = false;
          else
            to->modes[k] += from->modes[k];
        }
        to->modes_known &= from->modes_known;
      }
    }
    count = grouped;
  }
  unsigned matches = 0;
  for (unsigned i = 0; i < count; i++) {
    ph_park_t *p = &rows[i].park;
    if (q->region[0] && strcmp(q->region, p->region))
      continue;
    if (!contains(p->reference, q->search) && !contains(p->name, q->search))
      continue;
    rows[matches++] = rows[i];
  }
  for (unsigned i = 1; i < matches; i++) {
    activity_t row = rows[i];
    unsigned n = i;
    while (n && compare(&row, &rows[n - 1], q->sort) < 0) {
      rows[n] = rows[n - 1];
      n--;
    }
    rows[n] = row;
  }
  v->matched = matches;
  v->page = q->page;
  if (matches && v->page > (matches - 1) / PH_PAGE)
    v->page = (matches - 1) / PH_PAGE;
  unsigned selected = UINT_MAX;
  for (unsigned i = 0; i < matches; i++) {
    if (q->selected[0] && !strcmp(q->selected, rows[i].park.reference) &&
        (!q->selected_date || rows[i].park.last == q->selected_date))
      selected = i;
    if (i >= v->page * PH_PAGE && v->row_count < PH_PAGE)
      v->rows[v->row_count++] = rows[i].park;
  }
  if (selected == UINT_MAX && v->row_count)
    selected = v->page * PH_PAGE;
  if (selected != UINT_MAX) {
    v->has_selected = true;
    v->selected = rows[selected].park;
    memcpy(v->selected_mode_counts, rows[selected].modes,
           sizeof(v->selected_mode_counts));
    v->selected_modes_known = rows[selected].modes_known;
  }
  v->loaded = true;
  snprintf(v->message, sizeof(v->message),
           "POTA public profile / %u recent activation records%s / individual "
           "QSOs not supplied",
           v->activity_count, v->partial ? " / partial history" : "");
done:
  free(rows);
  free(regions);
  cJSON_Delete(root);
  return !v->failed;
}
#ifdef ESP_PLATFORM
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "network_gate.h"
#include "sd_storage.h"
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define LIMIT (96U * 1024U)
static uint32_t crc(const void *data, size_t n) {
  const uint8_t *p = data;
  uint32_t c = ~0U;
  while (n--) {
    c ^= *p++;
    for (unsigned i = 0; i < 8; i++)
      c = (c >> 1) ^ ((0 - (c & 1)) & 0xedb88320);
  }
  return c ^ ~0U;
}
static bool cache_path(char *out, size_t n, const char *directory,
                       const char *station, unsigned slot) {
  char call[20];
  if (!ph_station(station, call))
    return false;
  for (char *p = call; *p; p++)
    if (*p == '/')
      *p = '_';
  return snprintf(out, n, "%s/public-%s-%u.json", directory, call, slot) <
         (int)n;
}
static bool read_cache(const char *dir, const char *station, char *json,
                       char *scratch, int64_t *stamp, unsigned *slot) {
  bool found = false;
  char path[256], header[96];
  for (unsigned i = 0; i < 2; i++) {
    cache_path(path, sizeof(path), dir, station, i);
    FILE *f = fopen(path, "rb");
    if (!f)
      continue;
    long long at;
    unsigned checksum, length;
    bool ok =
        fgets(header, sizeof(header), f) &&
        sscanf(header, "POTAPUB1 %lld %x %u", &at, &checksum, &length) == 3 &&
        length < LIMIT;
    if (ok && (!found || at > *stamp)) {
      if (fread(scratch, 1, length, f) == length && fgetc(f) == EOF) {
        scratch[length] = 0;
        if (crc(scratch, length) == checksum) {
          memcpy(json, scratch, length + 1);
          *stamp = at;
          *slot = i;
          found = true;
        }
      }
    }
    fclose(f);
  }
  return found;
}
static bool save_cache(const char *dir, const char *station, const char *json,
                       int64_t stamp, unsigned previous) {
  char path[256], temporary[272];
  cache_path(path, sizeof(path), dir, station, 1 - previous);
  snprintf(temporary, sizeof(temporary), "%s.tmp", path);
  FILE *f = fopen(temporary, "wb");
  if (!f)
    return false;
  size_t length = strlen(json);
  bool ok = fprintf(f, "POTAPUB1 %lld %08x %u\n", (long long)stamp,
                    (unsigned)crc(json, length), (unsigned)length) > 0 &&
            fwrite(json, 1, length, f) == length && !fflush(f) &&
            !fsync(fileno(f));
  if (fclose(f))
    ok = false;
  if (ok) {
    remove(path);
    ok = rename(temporary, path) == 0;
  }
  if (!ok)
    remove(temporary);
  return ok;
}
typedef struct {
  char *body;
  size_t length;
  bool overflow;
} buffer_t;
static esp_err_t event(esp_http_client_event_t *e) {
  buffer_t *b = e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
    if ((size_t)e->data_len >= LIMIT - b->length)
      b->overflow = true;
    else {
      memcpy(b->body + b->length, e->data, e->data_len);
      b->length += e->data_len;
    }
  }
  return ESP_OK;
}
static char attempted_station[20];
static time_t next_attempt;
void pota_public_activity_load(const ph_query_t *q, bool refresh,
                               ph_view_t *v) {
  char *cached = allocate(LIMIT, 1), *fresh = allocate(LIMIT, 1);
  if (!cached || !fresh) {
    free(cached);
    free(fresh);
    memset(v, 0, sizeof(*v));
    v->failed = true;
    snprintf(v->message, sizeof(v->message),
             "POTA profile memory unavailable; retry");
    return;
  }
  const char *root;
  char dir[192];
  int64_t retrieved = 0;
  unsigned slot = 1;
  bool available = false;
  time_t now = time(NULL);
  if (sd_storage_acquire(1000, &root) == ESP_OK) {
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    mkdir(dir, 0775);
    available = read_cache(dir, q->station, cached, fresh, &retrieved, &slot);
    sd_storage_release();
  }
  bool due =
      !available || now < retrieved || now - retrieved >= 3600 || refresh;
  esp_err_t status = ESP_OK;
  if (due &&
      (!strcmp(attempted_station, q->station) ? now >= next_attempt : true)) {
    snprintf(attempted_station, 20, "%s", q->station);
    next_attempt = now + 60;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
            64 * 1024 ||
        !network_gate_acquire_named("POTA PROFILE DETAIL", pdMS_TO_TICKS(5000)))
      status = ESP_ERR_TIMEOUT;
    else {
      char encoded[64], url[160];
      unsigned n = 0;
      for (const char *p = q->station; *p && n < sizeof(encoded) - 4; p++) {
        if (*p == '/') {
          memcpy(encoded + n, "%2F", 3);
          n += 3;
        } else
          encoded[n++] = *p;
      }
      encoded[n] = 0;
      snprintf(url, sizeof(url), "https://api.pota.app/profile/%s", encoded);
      buffer_t body = {.body = fresh};
      esp_http_client_config_t cfg = {
          .url = url,
          .event_handler = event,
          .user_data = &body,
          .timeout_ms = 15000,
          .crt_bundle_attach = esp_crt_bundle_attach,
          .user_agent = "MissionControl-ESP32/2.1 personal POTA profile"};
      esp_http_client_handle_t client = esp_http_client_init(&cfg);
      status = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
      int code = client ? esp_http_client_get_status_code(client) : 0;
      if (client)
        esp_http_client_cleanup(client);
      network_gate_release();
      fresh[body.length] = 0;
      if (status == ESP_OK && (code != 200 || body.overflow))
        status = ESP_ERR_INVALID_RESPONSE;
      if (status == ESP_OK && sd_storage_acquire(1000, &root) == ESP_OK) {
        snprintf(dir, sizeof(dir), "%s/pota/history", root);
        if (ph_public_activity_parse(dir, q, fresh, v)) {
          if (save_cache(dir, q->station, fresh, now, slot)) {
            snprintf(cached, LIMIT, "%s", fresh);
            retrieved = now;
            available = true;
          } else
            status = ESP_FAIL;
        } else
          status = ESP_ERR_INVALID_RESPONSE;
        sd_storage_release();
      }
    }
  }
  if (available && sd_storage_acquire(1000, &root) == ESP_OK) {
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    ph_public_activity_parse(dir, q, cached, v);
    sd_storage_release();
    v->imported_at = retrieved;
    if (status != ESP_OK)
      v->failed = true;
  } else {
    memset(v, 0, sizeof(*v));
    v->source = PH_POTA_PROFILE;
    v->metric = q->metric;
    snprintf(v->station, 20, "%s", q->station);
    v->failed = true;
    snprintf(v->message, sizeof(v->message),
             "POTA profile detail unavailable (%s); retry Refresh POTA",
             esp_err_to_name(status));
  }
  ESP_LOGI("pota_public_activity",
           "source=%s rows=%u profile_total=%u partial=%d result=%s",
           q->station, v->activity_count, v->official_total, v->partial,
           esp_err_to_name(status));
  free(cached);
  free(fresh);
}
#endif
