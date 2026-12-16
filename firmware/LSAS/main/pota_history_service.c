#include "pota_history_service.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pota_dx_service.h"
#include "pota_park_metadata.h"
#include "pota_public_activity.h"
#include "pota_qrz_link.h"
#include "qrz_service.h"
#include "sd_storage.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
static SemaphoreHandle_t lock;
static ph_query_t requested;
static uint32_t sequence;
static bool running, import_pending;
static ph_view_t *published;
static void run(void *unused) {
  (void)unused;
  ph_view_t *next =
      heap_caps_calloc(1, sizeof(*next), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  uint32_t handled = 0;
  if (!next)
    goto finish;
  for (;;) {
    ph_query_t q;
    bool importing;
    uint32_t id;
    xSemaphoreTake(lock, portMAX_DELAY);
    q = requested;
    id = sequence;
    importing = import_pending;
    import_pending = false;
    xSemaphoreGive(lock);
    if (q.source == PH_POTA_PROFILE) {
      pota_public_activity_load(&q, importing, next);
      if (next->has_selected &&
          pota_metadata_refresh(next->selected.reference) == ESP_OK)
        pota_public_activity_load(&q, false, next);
      goto publish_view;
    }
    bool qrz_ready = true;
    if (q.source == PH_QRZ) {
      qrz_service_config_t config = {0};
      qrz_service_get_config(&config);
      qrz_ready = config.api_key_saved;
      if (qrz_ready) {
        if (importing)
          qrz_service_request_sync();
        else
          qrz_service_start();
      }
      importing = false;
    }
    const char *root = NULL;
    esp_err_t err = sd_storage_acquire(1500, &root);
    memset(next, 0, sizeof(*next));
    next->metric = q.metric;
    next->source = q.source;
    snprintf(next->station, 20, "%s", q.station);
    if (err == ESP_OK) {
      char directory[192], filename[256], call[20];
      snprintf(directory, sizeof(directory), "%s/pota/history", root);
      mkdir(directory, 0775);
      snprintf(call, 20, "%s", q.station);
      for (char *p = call; *p; p++)
        if (*p == '/')
          *p = '_';
      snprintf(filename, sizeof(filename), "%s/pota/%s-%s", root, call,
               q.source == PH_LOCAL_ADIF ? "history.adi" : "parks.jsonl");
      bool ok = true;
      char report[160] = {0};
      if (importing) {
        FILE *in = fopen(filename, "rb");
        if (!in) {
          ok = false;
          snprintf(report, sizeof(report), "File missing: pota/%.19s-%s", call,
                   q.source == PH_LOCAL_ADIF ? "history.adi" : "parks.jsonl");
        } else {
          ph_import_report_t counts;
          ok = ph_import(directory, q.station, q.source, in, time(NULL),
                         &counts, report, sizeof(report));
          fclose(in);
        }
      }
      ph_query(directory, &q, next);
      if (q.source == PH_QRZ && !next->loaded)
        snprintf(next->message, sizeof(next->message),
                 qrz_ready ? "QRZ is backfilling park references "
                             "automatically; no ADIF upload needed"
                           : "Configure QRZ Logbook API key in Settings to "
                             "link history automatically");
      if (importing && !ok) {
        next->failed = true;
        snprintf(next->message, sizeof(next->message), "%s", report);
      }
      snprintf(next->filename, sizeof(next->filename), "pota/%.19s-%s", call,
               q.source == PH_LOCAL_ADIF ? "history.adi" : "parks.jsonl");
      sd_storage_release();
      if (q.source == PH_QRZ && next->has_selected) {
        esp_err_t metadata = pota_metadata_refresh(next->selected.reference);
        if (metadata == ESP_OK && sd_storage_acquire(500, &root) == ESP_OK) {
          snprintf(directory, sizeof(directory), "%s/pota/history", root);
          ph_query(directory, &q, next);
          sd_storage_release();
        }
      }
    } else {
      next->failed = true;
      snprintf(next->message, sizeof(next->message),
               "SD unavailable or busy (%s). Retry when storage is ready.",
               esp_err_to_name(err));
    }
  publish_view:
    xSemaphoreTake(lock, portMAX_DELAY);
    handled = id;
    if (id == sequence) {
      next->revision = published->revision + 1;
      *published = *next;
      published->busy = false;
    }
    bool again = sequence != handled;
    if (!again)
      running = false;
    xSemaphoreGive(lock);
    if (!again)
      break;
    vTaskDelay(1);
  }
  free(next);
  vTaskDeleteWithCaps(NULL);
  return;
finish:
  xSemaphoreTake(lock, portMAX_DELAY);
  running = false;
  if (handled != sequence) {
    published->busy = false;
    published->failed = true;
    snprintf(published->message, sizeof(published->message),
             "History worker memory unavailable; retry");
    published->revision++;
  }
  xSemaphoreGive(lock);
  vTaskDeleteWithCaps(NULL);
}
void pota_history_request(const ph_query_t *q, bool import_file) {
  if (!q)
    return;
  if (q->source == PH_POTA_ACCOUNT) {
    pota_dx_parks_request(q, import_file);
    return;
  }
  if (!lock)
    lock = xSemaphoreCreateMutex();
  if (!lock)
    return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (!published)
    published = heap_caps_calloc(1, sizeof(*published),
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!published) {
    xSemaphoreGive(lock);
    return;
  } /* Clear previous operator/source immediately; never publish another scope's
       cache. */
  if (strcmp(published->station, q->station) ||
      published->source != q->source) {
    uint32_t r = published->revision;
    memset(published, 0, sizeof(*published));
    published->revision = r + 1;
    snprintf(published->station, 20, "%s", q->station);
    published->source = q->source;
  }
  if (!import_file &&
      (requested.source != q->source || strcmp(requested.station, q->station)))
    import_pending = false;
  requested = *q;
  sequence++;
  import_pending |= import_file;
  published->busy = true;
  bool start = !running;
  if (start)
    running = true;
  xSemaphoreGive(lock);
  if (start &&
      xTaskCreateWithCaps(run, "pota_history", 8192, NULL, 2, NULL,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    xSemaphoreTake(lock, portMAX_DELAY);
    running = false;
    published->busy = false;
    published->failed = true;
    snprintf(published->message, sizeof(published->message),
             "History worker could not start; retry");
    published->revision++;
    xSemaphoreGive(lock);
  }
}
bool pota_history_copy(ph_view_t *v) {
  if (!v || !lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  bool ok = published != NULL;
  if (ok)
    *v = *published;
  xSemaphoreGive(lock);
  return ok;
}

bool pota_history_sync_status(ph_sync_status_t *out) {
  if (!out)
    return false;
  memset(out, 0, sizeof(*out));
  qrz_sync_state_t q = {0};
  if (!qrz_service_copy_state(&q))
    return false;
  out->configured = q.api_key_saved;
  pota_qrz_link_state_t link = {0};
  pota_qrz_link_copy(&link);
  out->revision = link.revision;
  out->metadata_revision = pota_metadata_revision();
  out->busy = link.busy;
  out->fetching = q.status == QRZ_SYNC_CONNECTING ||
                  q.status == QRZ_SYNC_FETCHING ||
                  q.status == QRZ_SYNC_IMPORTING;
  out->next_check = q.status == QRZ_SYNC_CURRENT ? q.next_sync_utc : 0;
  snprintf(out->message, sizeof(out->message), "%s",
           !out->configured ? "QRZ API key required in Settings"
           : link.busy      ? link.message
           : out->fetching  ? q.message
           : q.status == QRZ_SYNC_ERROR || q.status == QRZ_SYNC_AUTH_REQUIRED
               ? q.message
           : link.error != ESP_OK ? link.message
           : link.message[0]      ? link.message
                                  : "QRZ-linked history / awaiting first sync");
  return true;
}
