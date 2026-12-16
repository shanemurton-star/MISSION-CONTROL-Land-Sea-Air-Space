#include "pota_park_metadata.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *str(const cJSON *j, const char *key) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, key);
  return cJSON_IsString(v) ? v->valuestring : "";
}
static bool decode(const char *reference, const char *json, ph_park_t *p) {
  cJSON *j = cJSON_ParseWithOpts(json, NULL, true);
  char ref[20];
  bool ok = j && cJSON_IsObject(j) && ph_reference(str(j, "reference"), ref) &&
            !strcmp(ref, reference) && str(j, "name")[0] &&
            strlen(str(j, "name")) < 96;
  memset(p, 0, sizeof(*p));
  if (ok) {
    snprintf(p->reference, 20, "%s", ref);
    const char *type = str(j, "parktypeDesc");
    snprintf(p->name, sizeof(p->name), "%s%s%s", str(j, "name"),
             type[0] ? " " : "", type);
    const char *region = str(j, "locationName");
    if (!region[0])
      region = str(j, "locationDesc");
    if (strlen(region) >= 48)
      ok = false;
    else
      snprintf(p->region, 48, "%s", region);
    const cJSON *lat = cJSON_GetObjectItemCaseSensitive(j, "latitude"),
                *lon = cJSON_GetObjectItemCaseSensitive(j, "longitude");
    if ((lat && !cJSON_IsNull(lat)) || (lon && !cJSON_IsNull(lon))) {
      ok = ok && cJSON_IsNumber(lat) && cJSON_IsNumber(lon);
      if (ok) {
        p->latitude = lat->valuedouble;
        p->longitude = lon->valuedouble;
        p->coordinates = isfinite(p->latitude) && isfinite(p->longitude) &&
                         fabs(p->latitude) <= 90 && fabs(p->longitude) <= 180;
        ok = p->coordinates;
      }
    }
  }
  cJSON_Delete(j);
  return ok;
}
static bool filename(char *out, size_t n, const char *dir, const char *ref) {
  char normal[20];
  if (!ph_reference(ref, normal) || strcmp(normal, ref))
    return false;
  return snprintf(out, n, "%s/metadata/%s.json", dir, normal) < (int)n;
}
bool ph_metadata_store(const char *dir, const char *ref, const char *json,
                       int64_t now) {
  ph_park_t p;
  if (!decode(ref, json, &p) || strlen(json) > 8192)
    return false;
  char path[288], tmp[296], folder[256];
  if (!filename(path, sizeof(path), dir, ref))
    return false;
  snprintf(folder, sizeof(folder), "%s/metadata", dir);
  mkdir(folder, 0775);
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return false; /* Store provider JSON without personal-credit interpretation;
                     bounded and revalidated on read. */
  bool ok = fprintf(f, "POTAPARK1 %lld\n%s", (long long)now, json) > 0 &&
            !fflush(f) && !fsync(fileno(f));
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
bool ph_metadata_get(const char *dir, const char *ref, ph_park_t *p,
                     int64_t *at) {
  char path[288];
  if (!filename(path, sizeof(path), dir, ref))
    return false;
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  char header[64];
  long long stamp = 0;
  bool ok = fgets(header, sizeof(header), f) &&
            sscanf(header, "POTAPARK1 %lld", &stamp) == 1;
  char *json = malloc(8194);
  if (!json) {
    fclose(f);
    return false;
  }
  size_t n = fread(json, 1, 8193, f);
  json[n] = 0;
  ok = ok && n <= 8192 && !ferror(f) && decode(ref, json, p);
  free(json);
  fclose(f);
  if (ok && at)
    *at = stamp;
  return ok;
}
#ifdef ESP_PLATFORM
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "network_gate.h"
#include "sd_storage.h"
#include <stdatomic.h>
#include <time.h>
typedef struct {
  char *data;
  size_t used;
  bool overflow;
} response_t;
static esp_err_t response(esp_http_client_event_t *e) {
  response_t *b = e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
    if ((size_t)e->data_len > 8192 - b->used)
      b->overflow = true;
    else {
      memcpy(b->data + b->used, e->data, e->data_len);
      b->used += e->data_len;
    }
  }
  return ESP_OK;
}
static int64_t next_request_us;
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static atomic_uint metadata_revision;
unsigned pota_metadata_revision(void) {
  return atomic_load(&metadata_revision);
}
esp_err_t pota_metadata_refresh(const char *reference) {
  char ref[20];
  if (!ph_reference(reference, ref) || strcmp(ref, reference))
    return ESP_ERR_INVALID_ARG;
  const char *root;
  char dir[192];
  int64_t retrieved = 0;
  ph_park_t p;
  time_t now = time(NULL);
  esp_err_t status = sd_storage_acquire(500, &root);
  if (status != ESP_OK)
    return status;
  snprintf(dir, sizeof(dir), "%s/pota/history", root);
  bool cached = ph_metadata_get(dir, ref, &p, &retrieved);
  sd_storage_release();
  if (cached && now >= retrieved && now - retrieved < 30LL * 86400)
    return ESP_OK;
  int64_t clock = esp_timer_get_time();
  portENTER_CRITICAL(&guard);
  bool waiting = clock < next_request_us;
  if (!waiting)
    next_request_us = clock + 30LL * 1000000;
  portEXIT_CRITICAL(&guard);
  if (waiting)
    return ESP_ERR_TIMEOUT;
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
          64 * 1024 ||
      !network_gate_acquire_named("POTA PARK", pdMS_TO_TICKS(5000)))
    return ESP_ERR_TIMEOUT;
  response_t buffer = {
      .data = heap_caps_calloc(8193, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
  if (!buffer.data) {
    network_gate_release();
    return ESP_ERR_NO_MEM;
  }
  char url[112];
  snprintf(url, sizeof(url), "https://api.pota.app/park/%s", ref);
  esp_http_client_config_t config = {
      .url = url,
      .event_handler = response,
      .user_data = &buffer,
      .timeout_ms = 10000,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .user_agent = "MissionControl-ESP32/2.1 personal park metadata"};
  esp_http_client_handle_t client = esp_http_client_init(&config);
  status = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
  int code = client ? esp_http_client_get_status_code(client) : 0;
  if (client)
    esp_http_client_cleanup(client);
  network_gate_release();
  buffer.data[buffer.used] = 0;
  if (status == ESP_OK &&
      (code != 200 || buffer.overflow || !decode(ref, buffer.data, &p)))
    status = ESP_ERR_INVALID_RESPONSE;
  portENTER_CRITICAL(&guard);
  next_request_us =
      esp_timer_get_time() + (status == ESP_OK ? 30LL : 300LL) * 1000000;
  portEXIT_CRITICAL(&guard);
  if (status == ESP_OK) {
    status = sd_storage_acquire(500, &root);
    if (status == ESP_OK) {
      snprintf(dir, sizeof(dir), "%s/pota/history", root);
      if (!ph_metadata_store(dir, ref, buffer.data, now))
        status = ESP_FAIL;
      sd_storage_release();
    }
    if (status == ESP_OK) {
      atomic_fetch_add(&metadata_revision, 1);
      ESP_LOGI("pota_metadata", "Cached verified public park metadata ref=%s",
               ref);
    }
  }
  free(buffer.data);
  return status;
}
static bool background_running;
static unsigned background_cursor;
static char background_station[20];
static void metadata_worker(void *arg) {
  char *station = arg;
  const char *root;
  char dir[192], reference[PH_REF] = {0};
  if (strcmp(background_station, station)) {
    snprintf(background_station, 20, "%s", station);
    background_cursor = 0;
  }
  if (sd_storage_acquire(500, &root) == ESP_OK) {
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    ph_metadata_next_missing(dir, station, &background_cursor, reference,
                             time(NULL));
    sd_storage_release();
  }
  if (reference[0]) {
    esp_err_t result = pota_metadata_refresh(reference);
    ESP_LOGI("pota_metadata", "Background ref=%s result=%s stack_unused=%u",
             reference, esp_err_to_name(result),
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
  }
  free(station);
  portENTER_CRITICAL(&guard);
  background_running = false;
  portEXIT_CRITICAL(&guard);
  vTaskDeleteWithCaps(NULL);
}
void pota_metadata_schedule(const char *station) {
  char normal[20];
  if (!ph_station(station, normal))
    return;
  portENTER_CRITICAL(&guard);
  bool busy = background_running;
  if (!busy)
    background_running = true;
  portEXIT_CRITICAL(&guard);
  if (busy)
    return;
  char *argument = heap_caps_calloc(20, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (argument)
    snprintf(argument, 20, "%s", normal);
  if (!argument || xTaskCreateWithCaps(
                       metadata_worker, "pota_metadata", 6144, argument, 2,
                       NULL, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    free(argument);
    portENTER_CRITICAL(&guard);
    background_running = false;
    portEXIT_CRITICAL(&guard);
  }
}
#endif
