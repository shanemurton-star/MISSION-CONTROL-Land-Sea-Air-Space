#include "pota_qrz_link.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pota_history.h"
#include "sd_storage.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static SemaphoreHandle_t lock;
static pota_qrz_link_state_t state;
static char backfill_station[20];
static int64_t next_full_attempt;
esp_err_t pota_qrz_link_init(void) {
  if (!lock)
    lock = xSemaphoreCreateMutex();
  return lock ? ESP_OK : ESP_ERR_NO_MEM;
}
static void publish(bool busy, esp_err_t error, const char *message) {
  xSemaphoreTake(lock, portMAX_DELAY);
  state.busy = busy;
  state.error = error;
  state.revision++;
  if (!busy)
    state.checked_at = time(NULL);
  snprintf(state.message, sizeof(state.message), "%s", message);
  xSemaphoreGive(lock);
}
bool pota_qrz_link_copy(pota_qrz_link_state_t *out) {
  if (!out || !lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  *out = state;
  xSemaphoreGive(lock);
  return true;
}
bool pota_qrz_link_needs_backfill(const char *station) {
  const char *root;
  char dir[192];
  if (sd_storage_acquire(1000, &root) != ESP_OK)
    return false;
  snprintf(dir, sizeof(dir), "%s/pota/history", root);
  bool needed = !ph_qrz_backfilled(dir, station);
  if (needed) {
    int64_t now = time(NULL);
    if (!strcmp(backfill_station, station) && now < next_full_attempt)
      needed = false;
    else {
      snprintf(backfill_station, 20, "%s", station);
      next_full_attempt = now + 3600;
    }
  }
  sd_storage_release();
  return needed;
}
static void pending_path(char *path, size_t n, const char *root) {
  snprintf(path, n, "%s/pota/history/qrz-pending-v1.txt", root);
}
static unsigned pending_sum(const char *call, bool full) {
  unsigned v = 2166136261U;
  for (const char *p = call; *p; p++)
    v = (v ^ (uint8_t)*p) * 16777619U;
  return (v ^ (unsigned)full) * 16777619U;
}
esp_err_t pota_qrz_link_prepare_locked(const char *root, const char *station,
                                       bool full) {
  char call[20], path[240], tmp[248], dir[192];
  if (!ph_station(station, call))
    return ESP_ERR_INVALID_ARG;
  snprintf(dir, sizeof(dir), "%s/pota/history", root);
  mkdir(dir, 0775);
  pending_path(path, sizeof(path), root);
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return ESP_FAIL;
  bool ok = fprintf(f, "POTAPEND1 %s %u %08x\n", call, full,
                    (unsigned)pending_sum(call, full)) > 0 &&
            !fflush(f) && !fsync(fileno(f));
  if (fclose(f))
    ok = false;
  if (ok)
    ok = rename(tmp, path) == 0;
  if (!ok)
    remove(tmp);
  return ok ? ESP_OK : ESP_FAIL;
}
esp_err_t pota_qrz_link_retry_pending(void) {
  const char *root;
  esp_err_t e = sd_storage_acquire(10000, &root);
  if (e != ESP_OK)
    return e;
  char path[240], line[96], call[20], normal[20];
  unsigned full = 0, sum = 0;
  pending_path(path, sizeof(path), root);
  FILE *f = fopen(path, "rb");
  if (!f) {
    sd_storage_release();
    return ESP_OK;
  }
  bool ok = fgets(line, sizeof(line), f) &&
            sscanf(line, "POTAPEND1 %19s %u %x", call, &full, &sum) == 3 &&
            full <= 1 && ph_station(call, normal) && !strcmp(call, normal) &&
            pending_sum(call, full) == sum;
  fclose(f);
  sd_storage_release();
  if (!ok)
    return ESP_ERR_INVALID_RESPONSE;
  ESP_LOGI("pota_qrz_link", "Retrying saved QRZ park batch for %s", call);
  return pota_qrz_link_sync(call, full, true);
}
typedef struct {
  char station[20];
  bool full, records;
  esp_err_t result;
  atomic_bool done;
} link_job_t;
static void worker(void *arg) {
  link_job_t *j = arg;
  const char *root = NULL;
  char message[144] =
      "POTA link: storage unavailable; QRZ logbook remains intact";
  j->result = sd_storage_acquire(15000, &root);
  if (j->result == ESP_OK) {
    char dir[192], filename[256];
    snprintf(dir, sizeof(dir), "%s/pota/history", root);
    mkdir(dir, 0775);
    snprintf(filename, sizeof(filename), "%s/logbook/backup/qrz_sync.adi.done",
             root);
    FILE *in = NULL;
    if (j->records) {
      char ready[256];
      snprintf(ready, sizeof(ready), "%s/logbook/import/qrz_sync.adi", root);
      in = fopen(ready, "rb");
      if (!in)
        in = fopen(filename, "rb");
    }
    bool empty = !j->records;
    if (empty) {
      snprintf(filename, sizeof(filename), "%s/pota/qrz-empty.adi.tmp", root);
      in = fopen(filename, "w+b");
    }
    if (!in) {
      j->result = ESP_ERR_NOT_FOUND;
      snprintf(message, sizeof(message),
               "QRZ raw records unavailable; retry Full Sync to recover park "
               "references");
    } else {
      ph_import_report_t report = {0};
      bool ok = j->full ? ph_import(dir, j->station, PH_QRZ, in, time(NULL),
                                    &report, message, sizeof(message))
                        : ph_merge_qrz(dir, j->station, in, time(NULL), &report,
                                       message, sizeof(message));
      fclose(in);
      if (empty)
        remove(filename);
      j->result = ok ? ESP_OK : ESP_FAIL;
      if (ok) {
        char pending[240];
        pending_path(pending, sizeof(pending), root);
        if (remove(pending) != 0 && access(pending, F_OK) == 0) {
          ok = false;
          j->result = ESP_FAIL;
        }
      }
      if (ok)
        snprintf(message, sizeof(message),
                 "QRZ-linked history: %u park records / %u QSO relations%s",
                 report.parks, report.relations,
                 report.relations
                     ? ""
                     : " / no structured park references returned");
      ESP_LOGI("pota_qrz_link", "result=%s parks=%u relations=%u full=%d",
               esp_err_to_name(j->result), report.parks, report.relations,
               j->full);
    }
    sd_storage_release();
  }
  ESP_LOGI("pota_qrz_link", "Sidecar stack reserve=%u",
           (unsigned)uxTaskGetStackHighWaterMark(NULL));
  publish(false, j->result, message);
  atomic_store_explicit(&j->done, true, memory_order_release);
  vTaskDeleteWithCaps(NULL);
}
esp_err_t pota_qrz_link_sync(const char *station, bool full, bool records) {
  if (!lock || !station)
    return ESP_ERR_INVALID_STATE;
  if (!full && !records) {
    if (state.error != ESP_OK)
      return state.error;
    publish(false, ESP_OK, "QRZ current / history retained / no new contacts");
    return ESP_OK;
  }
  link_job_t *j =
      heap_caps_calloc(1, sizeof(*j), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!j) {
    publish(false, ESP_ERR_NO_MEM,
            "POTA indexing memory busy; history retained");
    return ESP_ERR_NO_MEM;
  }
  snprintf(j->station, 20, "%s", station);
  j->full = full;
  j->records = records;
  atomic_init(&j->done, false);
  publish(true, ESP_OK, "Indexing QRZ park references on SD");
  if (xTaskCreateWithCaps(worker, "pota_qrz", 12288, j, 2, NULL,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    free(j);
    publish(false, ESP_ERR_NO_MEM,
            "POTA indexing memory busy; retry QRZ Full Sync");
    return ESP_ERR_NO_MEM;
  }
  while (!atomic_load_explicit(&j->done, memory_order_acquire))
    vTaskDelay(pdMS_TO_TICKS(10));
  esp_err_t result = j->result;
  free(j);
  return result;
}
