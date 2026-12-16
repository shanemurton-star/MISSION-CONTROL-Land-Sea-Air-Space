#include "pota_dx_service.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pota_account.h"
#include "pota_park_metadata.h"
#include "pota_service.h"
#include "sd_storage.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define alloc(n, s) heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static SemaphoreHandle_t lock;
static pd_query_t requested;
static uint32_t sequence;
static bool running, refresh_pending;
static pd_view_t *published;
static ph_view_t *park_published;
static pd_snapshot_t *snap[2];
static int64_t attempted[2];
static unsigned enrichment_cursor[2];
static char enrichment_selected[2][PH_REF];
static void filename(char *path, size_t n, const pd_query_t *q) {
  char call[20];
  snprintf(call, 20, "%s", q->station);
  for (char *p = call; *p; p++)
    if (*p == '/')
      *p = '_';
  snprintf(path, n, "pota/dx-%s-%s-v1.json", call,
           q->role == PH_HUNTED ? "hunter" : "activator");
}
static bool load_cache(const pd_query_t *q, pd_snapshot_t *s) {
  char path[96];
  filename(path, sizeof(path), q);
  size_t n = 0;
  if (sd_storage_blob_size(path, &n) != ESP_OK || n < 2 ||
      n > PD_MAX_BODY + 1024)
    return false;
  char *body = alloc(n + 1, 1);
  if (!body)
    return false;
  bool ok = sd_storage_read_blob(path, body, n) == ESP_OK;
  cJSON *j = ok ? cJSON_ParseWithOpts(body, NULL, true) : NULL;
  free(body);
  const cJSON *schema = cJSON_GetObjectItemCaseSensitive(j, "schema"),
              *call = cJSON_GetObjectItemCaseSensitive(j, "station"),
              *role = cJSON_GetObjectItemCaseSensitive(j, "role"),
              *at = cJSON_GetObjectItemCaseSensitive(j, "updated");
  char error[192];
  ok = j && cJSON_IsNumber(schema) && schema->valuedouble == 1 &&
       cJSON_IsString(call) && !strcmp(call->valuestring, q->station) &&
       cJSON_IsNumber(role) && role->valuedouble == q->role &&
       cJSON_IsNumber(at) && at->valuedouble >= 1577836800 &&
       at->valuedouble < 7258118400.0 &&
       (time(NULL) < 1577836800 || at->valuedouble <= time(NULL) + 300) &&
       floor(at->valuedouble) == at->valuedouble &&
       pd_decode(cJSON_GetObjectItemCaseSensitive(j, "data"), q->station,
                 q->role, (int64_t)at->valuedouble, s, error, sizeof(error));
  cJSON_Delete(j);
  return ok;
}
static esp_err_t save_cache(const pd_query_t *q, const cJSON *data,
                            int64_t at) {
  cJSON *j = cJSON_CreateObject();
  if (!j)
    return ESP_ERR_NO_MEM;
  cJSON_AddNumberToObject(j, "schema", 1);
  cJSON_AddStringToObject(j, "station", q->station);
  cJSON_AddNumberToObject(j, "role", q->role);
  cJSON_AddNumberToObject(j, "updated", at);
  cJSON_AddItemReferenceToObject(j, "data", (cJSON *)data);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return ESP_ERR_NO_MEM;
  char path[96];
  filename(path, sizeof(path), q);
  size_t n = strlen(body) + 1;
  esp_err_t e = n <= PD_MAX_BODY + 1024 ? sd_storage_write_blob(path, body, n)
                                        : ESP_ERR_INVALID_SIZE;
  free(body);
  return e;
}
static void park_metadata(pd_snapshot_t *s, const char *selected) {
  /* Never hold the SD lease across the whole park collection. */
  for (unsigned first = 0; first < s->parks; first += 16) {
    const char *root;
    if (sd_storage_acquire(40, &root) != ESP_OK)
      continue;
    char dir[192];
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    for (unsigned i = first; i < s->parks && i < first + 16; i++) {
      pd_park_t *p = &s->park[i];
      if (p->metadata_checked && strcmp(p->reference, selected))
        continue;
      ph_park_t meta;
      int64_t at;
      if (ph_metadata_get(dir, p->reference, &meta, &at)) {
        p->metadata_available = true;
        if (meta.name[0])
          snprintf(p->name, sizeof(p->name), "%s", meta.name);
        snprintf(p->region, sizeof(p->region), "%s", meta.region);
        p->latitude = meta.latitude;
        p->longitude = meta.longitude;
        p->coordinates = meta.coordinates;
      }
      p->metadata_checked = true;
    }
    sd_storage_release();
    vTaskDelay(1);
  }
}
static void park_view(const pd_snapshot_t *s, const pd_query_t *q,
                      const pd_view_t *status, ph_view_t *out) {
  pd_select_parks(s, &q->park_query, out);
  out->failed |= status->failed;
  if (status->message[0] && (status->failed || !out->loaded ||
                             strstr(status->message, "SD cache save failed")))
    snprintf(out->message, sizeof(out->message), "%.159s", status->message);
  pota_profile_result_t profile = {0};
  if (pota_service_copy_profile(&profile) && profile.snapshot.schema_version &&
      !strcmp(profile.snapshot.callsign, q->station)) {
    out->official_total_known = true;
    out->official_total = q->role == PH_HUNTED
                              ? profile.snapshot.hunter_parks
                              : profile.snapshot.activator_parks;
    out->partial = out->loaded && out->parks != out->official_total;
    if (out->partial)
      snprintf(out->message, sizeof(out->message),
               "POTA profile: %u parks / account list: %u; totals differ.",
               out->official_total, out->parks);
  }
}

static void build(const pd_query_t *q, bool force, pd_view_t *v,
                  ph_view_t *parks) {
  unsigned role = q->role;
  char message[192] = {0};
  bool failed = false, retry_network = false;
  int64_t retry_us = 0;
  if (!snap[role])
    snap[role] = alloc(1, sizeof(*snap[role]));
  if (!snap[role]) {
    memset(v, 0, sizeof(*v));
    v->failed = true;
    snprintf(v->message, sizeof(v->message),
             "Entity explorer memory unavailable; retry");
    return;
  }
  pd_snapshot_t *s = snap[role];
  if (s->park && (strcmp(s->station, q->station) || s->role != role)) {
    pd_clear(s);
    attempted[role] = 0;
  }
  if (!s->park)
    load_cache(q, s);
  time_t now = time(NULL);
  bool due = !s->park || now < s->updated || now - s->updated >= 3600;
  int64_t mono = esp_timer_get_time();
  if (force || due) {
    if (attempted[role] && mono - attempted[role] < 60000000) {
      retry_us = attempted[role] + 60000000;
      retry_network = true;
      snprintf(message, sizeof(message),
               "Recent POTA summary request / refresh queued within its "
               "one-minute budget");
    } else {
      attempted[role] = mono;
      cJSON *data = NULL;
      esp_err_t e =
          pota_account_park_stats(q->station, role == PH_ACTIVATED, &data);
      attempted[role] = esp_timer_get_time();
      if (e == ESP_OK) {
        if (pd_decode(data, q->station, q->role, time(NULL), s, message,
                      sizeof(message))) {
          e = save_cache(q, data, s->updated);
          snprintf(message, sizeof(message),
                   e == ESP_OK
                       ? (q->park_mode ? "Official POTA park summary updated"
                                       : "Official POTA park totals / contact "
                                         "rows are QRZ-linked and partial")
                       : "Official POTA totals loaded / SD cache save failed");
          ESP_LOGI("pota_dx", "summary role=%u entities=%u parks=%u cache=%s",
                   role, s->entities, s->parks, esp_err_to_name(e));
        } else {
          failed = true;
          ESP_LOGW("pota_dx", "unsupported_summary role=%u: %s", role, message);
        }
      } else {
        failed = true;
        if (e == ESP_ERR_TIMEOUT || e == ESP_ERR_NO_MEM || e == ESP_FAIL) {
          retry_us = attempted[role] + 60000000;
          retry_network = true;
        }
        snprintf(message, sizeof(message),
                 retry_network
                     ? "POTA summary unavailable (%s) / automatic retry "
                       "queued; saved data retained"
                     : "POTA summary unavailable (%s); saved data retained",
                 esp_err_to_name(e));
      }
      cJSON_Delete(data);
    }
  }
  now = time(NULL);
  pd_select(s, q, v);
  v->failed = failed;
  v->retry_us = retry_us;
  v->retry_network = retry_network;
  v->stale = v->loaded && (now < s->updated || now - s->updated >= 3600);
  if (message[0])
    snprintf(v->message, sizeof(v->message), "%s", message);
  else
    snprintf(v->message, sizeof(v->message),
             q->park_mode ? "Official POTA park summaries"
                          : "Official POTA park totals / QRZ-linked contact "
                            "history is partial");
  if (q->park_mode && parks) {
    park_metadata(s, q->park_query.selected);
    park_view(s, q, v, parks);
    const char *missing = NULL;
    unsigned candidate = 0;
    bool prefer_selected =
        parks->has_selected &&
        strcmp(enrichment_selected[role], parks->selected.reference);
    for (unsigned step = 0; step < s->parks; step++) {
      unsigned i = (enrichment_cursor[role] + step) % s->parks;
      if (s->park[i].metadata_available)
        continue;
      if (!missing) {
        missing = s->park[i].reference;
        candidate = i;
      }
      if (prefer_selected &&
          !strcmp(s->park[i].reference, parks->selected.reference)) {
        missing = s->park[i].reference;
        candidate = i;
        break;
      }
    }
    if (missing) {
      char ref[PH_REF];
      snprintf(ref, sizeof(ref), "%s", missing);
      enrichment_cursor[role] = candidate + 1;
      if (parks->has_selected && !strcmp(ref, parks->selected.reference))
        snprintf(enrichment_selected[role], PH_REF, "%s", ref);
      if (pota_metadata_refresh(ref) == ESP_OK) {
        park_metadata(s, ref);
        park_view(s, q, v, parks);
      }
    }
    ESP_LOGI(
        "pota_dx", "official_park_list parks=%u profile=%u mapped=%u loaded=%d",
        parks->parks, parks->official_total, parks->map_known, parks->loaded);
    return;
  }
  pota_account_state_t account = {0};
  if (pota_account_copy(&account) && account.dx_known &&
      !strcmp(account.station, q->station)) {
    v->award_known = true;
    v->official_total =
        role == PH_HUNTED ? account.hunter_dx : account.activator_dx;
    if (v->loaded && v->official_total != v->entities)
      snprintf(v->message, sizeof(v->message),
               "POTA award: %u entities / park summary: %u; coverage differs. "
               "Linked QSOs are partial.",
               v->official_total, v->entities);
  }
  if (v->loaded && v->selected[0]) {
    char (*refs)[PH_REF] = NULL;
    unsigned n = 0;
    if (pd_refs(s, v->selected, &refs, &n)) {
      const char *root;
      if (sd_storage_acquire(1500, &root) == ESP_OK) {
        char dir[192];
        snprintf(dir, sizeof(dir), "%s/pota/history", root);
        ph_linked_contacts(dir, q->station, q->role,
                           (const char (*)[PH_REF])refs, n, q->contact_page,
                           &v->contacts);
        sd_storage_release();
      } else
        v->contacts.failed = true;
      free(refs);
    } else
      v->contacts.failed = true;
    if (v->contacts.failed && !v->retry_us) {
      v->retry_us = esp_timer_get_time() + 30000000;
      v->retry_network = false;
    }
  }
}
static void run(void *unused) {
  (void)unused;
  pd_view_t *v = alloc(1, sizeof(*v));
  ph_view_t *parks = NULL;
  for (;;) {
    xSemaphoreTake(lock, portMAX_DELAY);
    pd_query_t q = requested;
    unsigned id = sequence;
    bool force = refresh_pending;
    refresh_pending = false;
    xSemaphoreGive(lock);
    if (q.park_mode && !parks)
      parks = alloc(1, sizeof(*parks));
    if (parks)
      memset(parks, 0, sizeof(*parks));
    if (v)
      build(&q, force, v, parks);
    if (q.park_mode && parks && v && v->failed && !parks->loaded) {
      parks->failed = true;
      snprintf(parks->message, sizeof(parks->message), "%.159s", v->message);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    if (id == sequence) {
      unsigned revision = published->revision + 1;
      if (v)
        *published = *v;
      else {
        published->failed = true;
        snprintf(published->message, sizeof(published->message),
                 "Explorer memory unavailable; retry");
      }
      published->revision = revision;
      if (q.park_mode && park_published) {
        unsigned prev = park_published->revision;
        if (parks)
          *park_published = *parks;
        if (!parks || !v) {
          memset(park_published, 0, sizeof(*park_published));
          park_published->failed = true;
          snprintf(park_published->message, sizeof(park_published->message),
                   "Official park list memory unavailable; retry");
        }
        snprintf(park_published->station, sizeof(park_published->station), "%s",
                 q.station);
        park_published->source = PH_POTA_ACCOUNT;
        park_published->metric = q.park_query.metric;
        park_published->revision = prev + 1;
        park_published->busy = false;
      }
      published->busy = false;
      running = false;
      xSemaphoreGive(lock);
      break;
    }
    xSemaphoreGive(lock);
    vTaskDelay(1);
  }
  free(v);
  free(parks);
  vTaskDelete(NULL);
}
void pota_dx_request(const pd_query_t *q, bool refresh) {
  char call[20];
  if (!q || (unsigned)q->role > PH_ACTIVATED || !ph_station(q->station, call) ||
      strcmp(call, q->station))
    return;
  if (!lock)
    lock = xSemaphoreCreateMutex();
  if (!lock)
    return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (!published)
    published = alloc(1, sizeof(*published));
  if (!published) {
    xSemaphoreGive(lock);
    return;
  }
  if (strcmp(published->station, q->station) || published->role != q->role ||
      requested.park_mode != q->park_mode) {
    unsigned rev = published->revision;
    memset(published, 0, sizeof(*published));
    published->revision = rev + 1;
    published->role = q->role;
    snprintf(published->station, 20, "%s", q->station);
  }
  if (q->park_mode) {
    if (!park_published)
      park_published = alloc(1, sizeof(*park_published));
    if (!park_published) {
      xSemaphoreGive(lock);
      return;
    }
    if (strcmp(park_published->station, q->station) ||
        park_published->metric != q->park_query.metric) {
      unsigned r = park_published->revision;
      memset(park_published, 0, sizeof(*park_published));
      park_published->revision = r + 1;
    }
    snprintf(park_published->station, sizeof(park_published->station), "%s",
             q->station);
    park_published->source = PH_POTA_ACCOUNT;
    park_published->metric = q->park_query.metric;
    park_published->busy = true;
  }
  requested = *q;
  sequence++;
  refresh_pending |= refresh;
  published->busy = true;
  bool start = !running;
  if (start)
    running = true;
  xSemaphoreGive(lock);
  if (start && xTaskCreate(run, "pota_dx", 16384, NULL, 2, NULL) != pdPASS) {
    xSemaphoreTake(lock, portMAX_DELAY);
    running = false;
    published->busy = false;
    published->failed = true;
    published->revision++;
    if (q->park_mode && park_published) {
      park_published->busy = false;
      park_published->failed = true;
      park_published->revision++;
      snprintf(park_published->message, sizeof(park_published->message),
               "Official park worker could not start; retry");
    }
    snprintf(published->message, sizeof(published->message),
             "Could not start entity explorer; retry");
    xSemaphoreGive(lock);
  }
}
bool pota_dx_copy(pd_view_t *v) {
  if (!v || !lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  bool ok = published != NULL;
  if (ok)
    *v = *published;
  xSemaphoreGive(lock);
  return ok;
}

bool pota_dx_retry_due(const pd_view_t *v) {
  return pd_retry_ready(v, esp_timer_get_time());
}

void pota_dx_parks_request(const ph_query_t *q, bool refresh) {
  if (!q || q->source != PH_POTA_ACCOUNT || q->role > PH_ACTIVATED)
    return;
  pd_query_t request = {.role = q->role, .park_mode = true, .park_query = *q};
  snprintf(request.station, sizeof(request.station), "%s", q->station);
  pota_dx_request(&request, refresh);
}
bool pota_dx_parks_copy(ph_view_t *out) {
  if (!out || !lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  bool ok = requested.park_mode && park_published;
  if (ok)
    *out = *park_published;
  xSemaphoreGive(lock);
  return ok;
}
