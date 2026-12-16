#include "pota_catalogue.h"
#include "cJSON.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
bool pota_catalogue_parse(const char *json, pota_catalogue_t *out) {
  memset(out, 0, sizeof(*out));
  cJSON *root = cJSON_ParseWithOpts(json, NULL, true);
  bool ok = cJSON_IsArray(root), us_seen = false;
  const cJSON *r;
  cJSON_ArrayForEach(r, root) {
    if (!ok || out->count == PC_PROGRAMS) {
      ok = false;
      break;
    }
    const cJSON *prefix = cJSON_GetObjectItemCaseSensitive(r, "prefix"),
                *parks = cJSON_GetObjectItemCaseSensitive(r, "parks");
    if (!cJSON_IsString(prefix) || !cJSON_IsNumber(parks) ||
        !isfinite(parks->valuedouble) || parks->valuedouble < 0 ||
        parks->valuedouble > 1000000 ||
        floor(parks->valuedouble) != parks->valuedouble) {
      ok = false;
      break;
    }
    size_t len = strlen(prefix->valuestring);
    if (!len || len >= 8) {
      ok = false;
      break;
    }
    for (size_t n = 0; n < len; n++)
      if (!isupper((unsigned char)prefix->valuestring[n]) &&
          !isdigit((unsigned char)prefix->valuestring[n]))
        ok = false;
    for (unsigned n = 0; n < out->count; n++)
      if (!strcmp(out->prefixes[n], prefix->valuestring))
        ok = false;
    if (!ok)
      break;
    snprintf(out->prefixes[out->count], 8, "%s", prefix->valuestring);
    out->totals[out->count++] = (unsigned)parks->valuedouble;
    unsigned *total =
        !strcmp(prefix->valuestring, "US") ? &out->us : &out->outside;
    if (UINT_MAX - *total < (unsigned)parks->valuedouble) {
      ok = false;
      break;
    }
    *total += (unsigned)parks->valuedouble;
    if (!strcmp(prefix->valuestring, "US"))
      us_seen = true;
  }
  cJSON_Delete(root);
  return ok && us_seen && out->count > 1 && out->us && out->outside;
}
#ifdef ESP_PLATFORM
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "network_gate.h"
#include "sd_storage.h"
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define PC_LIMIT (1024U * 1024U)
static SemaphoreHandle_t lock;
static bool running;
static char requested[20];
static pota_coverage_t state;
static time_t next_attempt;
static uint32_t crc(const char *s, size_t n) {
  uint32_t c = ~0U;
  while (n--) {
    c ^= (uint8_t)*s++;
    for (unsigned k = 0; k < 8; k++)
      c = (c >> 1) ^ ((0 - (c & 1)) & 0xedb88320);
  }
  return c ^ ~0U;
}
/* Two independently validated compact snapshots; never cache the large nested
 * response. An interrupted write cannot replace the preceding valid slot. */
static bool load(const char *dir, char *buf, pota_catalogue_t *cat, int64_t *at,
                 unsigned *slot) {
  bool found = false;
  char path[240], header[96];
  for (unsigned i = 0; i < 2; i++) {
    snprintf(path, sizeof(path), "%s/catalogue-%u.json", dir, i);
    FILE *f = fopen(path, "rb");
    if (!f)
      continue;
    long long stamp = 0;
    unsigned n = 0, sum = 0;
    bool ok = fgets(header, sizeof(header), f) &&
              sscanf(header, "POTACAT1 %lld %u %x", &stamp, &n, &sum) == 3 &&
              n < PC_LIMIT;
    if (ok && (!found || stamp > *at) && fread(buf, 1, n, f) == n &&
        fgetc(f) == EOF) {
      buf[n] = 0;
      if (crc(buf, n) == sum) {
        pota_catalogue_t candidate;
        if (pota_catalogue_parse(buf, &candidate)) {
          *cat = candidate;
          *at = stamp;
          *slot = i;
          found = true;
        }
      }
    }
    fclose(f);
  }
  return found;
}
static bool save(const char *dir, char *buf, pota_catalogue_t *cat, int64_t at,
                 unsigned slot) {
  size_t n = 0;
  buf[n++] = '[';
  for (unsigned i = 0; i < cat->count; i++)
    n += snprintf(buf + n, PC_LIMIT - n, "%s{\"prefix\":\"%s\",\"parks\":%u}",
                  i ? "," : "", cat->prefixes[i], cat->totals[i]);
  buf[n++] = ']';
  buf[n] = 0;
  char path[240], tmp[248];
  snprintf(path, sizeof(path), "%s/catalogue-%u.json", dir, 1 - slot);
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return false;
  bool ok = fprintf(f, "POTACAT1 %lld %u %08x\n", (long long)at, (unsigned)n,
                    (unsigned)crc(buf, n)) > 0 &&
            fwrite(buf, 1, n, f) == n && !fflush(f) && !fsync(fileno(f));
  if (fclose(f))
    ok = false;
  if (ok) {
    remove(path);
    ok = rename(tmp, path) == 0;
  }
  if (!ok)
    remove(tmp);
  return ok;
}
typedef struct {
  char *data;
  size_t n;
  bool overflow;
} response_t;
static esp_err_t event(esp_http_client_event_t *e) {
  response_t *r = e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
    if ((size_t)e->data_len >= PC_LIMIT - r->n)
      r->overflow = true;
    else {
      memcpy(r->data + r->n, e->data, e->data_len);
      r->n += e->data_len;
    }
  }
  return ESP_OK;
}
static void worker(void *arg) {
  (void)arg;
  char station[20];
  xSemaphoreTake(lock, portMAX_DELAY);
  snprintf(station, 20, "%s", requested);
  xSemaphoreGive(lock);
  pota_coverage_t result = {0};
  snprintf(result.station, 20, "%s", station);
  char *buf =
      heap_caps_calloc(PC_LIMIT, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  pota_catalogue_t *cat =
      heap_caps_calloc(1, sizeof(*cat), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  const char *root;
  char dir[192];
  unsigned slot = 1;
  time_t now = time(NULL);
  esp_err_t error = ESP_OK;
  if (!buf || !cat) {
    error = ESP_ERR_NO_MEM;
    goto done;
  }
  if (sd_storage_acquire(5000, &root) == ESP_OK) {
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    mkdir(dir, 0775);
    result.catalogue_loaded = load(dir, buf, cat, &result.catalogue_at, &slot);
    sd_storage_release();
  }
  if ((!result.catalogue_loaded || now < result.catalogue_at ||
       now - result.catalogue_at >= 7 * 86400) &&
      now >= next_attempt) {
    next_attempt = now + 900;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
            64 * 1024 ||
        !network_gate_acquire_named("POTA CATALOGUE", pdMS_TO_TICKS(5000)))
      error = ESP_ERR_TIMEOUT;
    else {
      response_t body = {.data = buf};
      esp_http_client_config_t cfg = {
          .url = "https://api.pota.app/programs/locations",
          .crt_bundle_attach = esp_crt_bundle_attach,
          .timeout_ms = 20000,
          .event_handler = event,
          .user_data = &body,
          .user_agent = "MissionControl-ESP32/2.1 personal POTA catalogue"};
      esp_http_client_handle_t h = esp_http_client_init(&cfg);
      error = h ? esp_http_client_perform(h) : ESP_ERR_NO_MEM;
      int code = h ? esp_http_client_get_status_code(h) : 0;
      if (h)
        esp_http_client_cleanup(h);
      network_gate_release();
      buf[body.n] = 0;
      if (error == ESP_OK && (code != 200 || body.overflow))
        error = ESP_ERR_INVALID_RESPONSE;
      pota_catalogue_t *fresh = heap_caps_calloc(
          1, sizeof(*fresh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (error == ESP_OK && (!fresh || !pota_catalogue_parse(buf, fresh)))
        error = fresh ? ESP_ERR_INVALID_RESPONSE : ESP_ERR_NO_MEM;
      if (error == ESP_OK) {
        *cat = *fresh;
        result.catalogue_loaded = true;
        result.catalogue_at = now;
        if (sd_storage_acquire(5000, &root) == ESP_OK) {
          snprintf(dir, sizeof(dir), "%s/pota/history", root);
          if (!save(dir, buf, cat, now, slot))
            error = ESP_FAIL;
          sd_storage_release();
        } else
          error = ESP_ERR_TIMEOUT;
      }
      free(fresh);
    }
  }
  if (result.catalogue_loaded) {
    result.us_possible = cat->us;
    result.outside_possible = cat->outside;
  }
  if (sd_storage_acquire(10000, &root) == ESP_OK) {
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    result.history_loaded =
        ph_hunted_counts(dir, station, result.catalogue_loaded ? cat : NULL,
                         &result.us, &result.outside, &result.unknown);
    sd_storage_release();
  }
done:
  snprintf(result.message, sizeof(result.message), "QRZ-linked parks / %s%s",
           result.catalogue_loaded ? "POTA-listed totals"
                                   : "catalogue unavailable",
           error == ESP_OK ? "" : " / retry pending");
  free(buf);
  free(cat);
  xSemaphoreTake(lock, portMAX_DELAY);
  result.revision = state.revision + 1;
  state = result;
  running = false;
  xSemaphoreGive(lock);
  ESP_LOGI("pota_coverage", "%s US=%u/%u outside=%u/%u unmatched=%u result=%s",
           station, result.us, result.us_possible, result.outside,
           result.outside_possible, result.unknown, esp_err_to_name(error));
  vTaskDeleteWithCaps(NULL);
}
void pota_coverage_request(const char *station) {
  if (!station || !station[0])
    return;
  if (!lock)
    lock = xSemaphoreCreateMutex();
  if (!lock)
    return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (running) {
    xSemaphoreGive(lock);
    return;
  }
  snprintf(requested, 20, "%s", station);
  running = true;
  xSemaphoreGive(lock);
  if (xTaskCreateWithCaps(worker, "pota_coverage", 12288, NULL, 2, NULL,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    xSemaphoreTake(lock, portMAX_DELAY);
    running = false;
    xSemaphoreGive(lock);
  }
}
bool pota_coverage_copy(const char *station, pota_coverage_t *out) {
  if (!lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  bool ok = !strcmp(state.station, station);
  if (ok)
    *out = state;
  xSemaphoreGive(lock);
  return ok;
}
#endif
