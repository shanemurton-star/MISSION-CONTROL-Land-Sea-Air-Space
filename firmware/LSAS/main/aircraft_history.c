#include "aircraft_history.h"
#include "aircraft_year_store.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sd_storage.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
typedef struct {
  bool query, year, maintenance;
  uint8_t retries;
  uint32_t page, generation;
  char hex[8];
  ah_record_t record;
} job_t;
static QueueHandle_t jobs;
static SemaphoreHandle_t guard;
static aircraft_history_result_t latest;
static aircraft_history_status_t status = {.enabled = true, .budget_mib = 128};
static uint32_t generation;
static void failure(esp_err_t e, const char *text) {
  xSemaphoreTake(guard, portMAX_DELAY);
  status.error = e;
  status.paused = e != ESP_OK;
  snprintf(status.message, sizeof(status.message), "%s", text);
  xSemaphoreGive(guard);
}
static void worker(void *unused) {
  (void)unused;
  job_t j;
  uint64_t used = 0;
  bool usage_loaded = false;
  int64_t retention_day = 0;
  ay_store_t *years =
      heap_caps_calloc(8, sizeof(*years), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  unsigned year_slot = 0;
  uint32_t card_generation = 0;
  job_t deferred = {0};
  bool pending = false;
  TickType_t full_retry = 0;
  for (;;) {
    if (pending) {
      j = deferred;
      pending = false;
    } else if (xQueueReceive(jobs, &j, portMAX_DELAY) != pdTRUE)
      continue;
    aircraft_history_status_t config;
    xSemaphoreTake(guard, portMAX_DELAY);
    config = status;
    xSemaphoreGive(guard);
    if (!j.query && !config.enabled)
      continue;
    if (!j.query && config.paused && config.error == ESP_ERR_NO_MEM) {
      if (xTaskGetTickCount() - full_retry < pdMS_TO_TICKS(60000))
        continue;
      full_retry = xTaskGetTickCount();
      usage_loaded = false;
    }
    const char *root = NULL;
    esp_err_t locked = sd_storage_acquire(40, &root);
    if (locked != ESP_OK) {
      usage_loaded = false;
      failure(locked, "History not saved / SD unavailable or busy");
      if (j.query) {
        xSemaphoreTake(guard, portMAX_DELAY);
        if (latest.revision == j.generation) {
          latest.loading = false;
          latest.error = AH_IO;
        }
        xSemaphoreGive(guard);
      }
      if (j.year && !j.query && locked == ESP_ERR_TIMEOUT && j.retries < 3) {
        j.retries++;
        xQueueSend(jobs, &j, 0);
      }
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    if (!usage_loaded || card_generation != sd_storage_generation() ||
        retention_day != time(NULL) / 86400) {
      used = ah_usage(root) + ay_usage(root, time(NULL), true);
      if (years)
        memset(years, 0, 8 * sizeof(*years));
      retention_day = time(NULL) / 86400;
      usage_loaded = true;
      card_generation = sd_storage_generation();
    }
    if (j.maintenance) {
      sd_storage_release();
      xSemaphoreTake(guard, portMAX_DELAY);
      status.used = used;
      xSemaphoreGive(guard);
      failure(used < (uint64_t)config.budget_mib * 1024 * 1024 ? ESP_OK
                                                               : ESP_ERR_NO_MEM,
              used < (uint64_t)config.budget_mib * 1024 * 1024
                  ? "SD archive ready / 365-day watch retention"
                  : "Archive budget full / increase budget");
      continue;
    }
    if (j.year) {
      ay_store_t *store = NULL;
      ah_error_t e = AH_IO;
      if (years) {
        for (unsigned i = 0; i < 8; i++)
          if (years[i].directory[0] && !strcmp(years[i].hex, j.hex) &&
              years[i].today == time(NULL) / 86400) {
            store = &years[i];
            break;
          }
        if (!store) {
          store = &years[year_slot++ % 8];
          e = ay_open(store, root, j.hex, time(NULL), !j.query);
        } else
          e = store->total ? AH_OK : AH_EMPTY;
      }
      if (j.query) {
        aircraft_history_result_t r = {.page = j.page,
                                       .revision = j.generation,
                                       .error = e,
                                       .year_archive = true};
        memcpy(r.hex, j.hex, 8);
        if (store) {
          r.total = store->total;
          r.last = store->last;
          if (e == AH_OK)
            r.error = ay_page(store, j.page, r.rows, &r.count);
        }
        sd_storage_release();
        xSemaphoreTake(guard, portMAX_DELAY);
        if (latest.revision == j.generation)
          latest = r;
        status.used = used;
        xSemaphoreGive(guard);
        continue;
      }
      if (store && (e == AH_OK || e == AH_EMPTY)) {
        uint32_t before = store->total;
        uint64_t budget = (uint64_t)config.budget_mib * 1024 * 1024;
        e = ay_append(store, &j.record, budget > used ? budget - used : 0);
        if (e == AH_OK && store->total >= before)
          used += (store->total - before) * sizeof(ah_record_t);
      }
      if (store && e == AH_OK) {
        aircraft_history_result_t refreshed = {0};
        bool refresh_view = false;
        xSemaphoreTake(guard, portMAX_DELAY);
        if (latest.year_archive && !latest.loading &&
            !strcmp(latest.hex, j.hex)) {
          refreshed = latest;
          refresh_view = true;
        }
        xSemaphoreGive(guard);
        if (refresh_view) {
          refreshed.total = store->total;
          refreshed.last = store->last;
          refreshed.error =
              ay_page(store, refreshed.page, refreshed.rows, &refreshed.count);
          xSemaphoreTake(guard, portMAX_DELAY);
          if (latest.revision == refreshed.revision) {
            refreshed.revision = ++generation;
            latest = refreshed;
          }
          xSemaphoreGive(guard);
        }
      }
      sd_storage_release();
      xSemaphoreTake(guard, portMAX_DELAY);
      status.used = used;
      xSemaphoreGive(guard);
      if (e != AH_OK && e != AH_EMPTY) {
        usage_loaded = false;
        if (store)
          store->directory[0] = 0;
      }
      failure(e == AH_OK || e == AH_EMPTY ? ESP_OK
              : e == AH_FULL              ? ESP_ERR_NO_MEM
                                          : ESP_FAIL,
              e == AH_OK || e == AH_EMPTY
                  ? "30-minute watch saved / rolling 365 UTC days"
              : e == AH_FULL
                  ? "Archive paused / budget or card full"
                  : "Watch archive error / existing history retained");
      continue;
    }
    ah_store_t store;
    ah_error_t e = ah_open(&store, root, j.hex, !j.query);
    if (j.query) {
      aircraft_history_result_t r = {.page = j.page,
                                     .revision = j.generation,
                                     .error = e,
                                     .total = store.count};
      memcpy(r.hex, j.hex, 8);
      r.last = store.last;
      if (e == AH_OK)
        r.error = ah_page(&store, j.page, r.rows, &r.count);
      sd_storage_release();
      xSemaphoreTake(guard, portMAX_DELAY);
      if (latest.revision == j.generation)
        latest = r;
      status.used = used;
      xSemaphoreGive(guard);
      continue;
    }
    if (e == AH_OK || e == AH_EMPTY) {
      ah_record_t batch[4], previous = store.last;
      unsigned count = 0;
      char hex[8];
      memcpy(hex, j.hex, 8);
      for (unsigned taken = 0; taken < 4; taken++) {
        if ((!store.count && !count) ||
            ah_should_append(&previous, &j.record)) {
          batch[count++] = j.record;
          previous = j.record;
        }
        if (taken == 3 || xQueueReceive(jobs, &deferred, 0) != pdTRUE)
          break;
        if (deferred.query || deferred.year || deferred.maintenance ||
            strcmp(deferred.hex, hex)) {
          pending = true;
          break;
        }
        j = deferred;
      }
      if (count) {
        uint64_t budget = (uint64_t)config.budget_mib * 1024 * 1024;
        uint64_t before_bytes = store.disk_bytes;
        e = ah_append_batch(&store, batch, count,
                            budget > used ? budget - used : 0);
        used = used >= before_bytes ? used - before_bytes + store.disk_bytes
                                    : store.disk_bytes;
      }
    }
    if (e != AH_OK && e != AH_EMPTY) {
      usage_loaded = false;
      if (e == AH_FULL)
        full_retry = xTaskGetTickCount();
    }
    sd_storage_release();
    xSemaphoreTake(guard, portMAX_DELAY);
    status.used = used;
    xSemaphoreGive(guard);
    failure(e == AH_OK || e == AH_EMPTY ? ESP_OK
            : e == AH_FULL              ? ESP_ERR_NO_MEM
                                        : ESP_FAIL,
            e == AH_OK || e == AH_EMPTY ? "SD observation archive ready"
            : e == AH_FULL
                ? "Archive paused / budget or card full; increase budget or "
                  "free space"
                : "Archive error / check SD; existing history retained");
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
esp_err_t aircraft_history_init(void) {
  if (jobs)
    return ESP_OK;
  guard = xSemaphoreCreateMutex();
  jobs = xQueueCreate(16, sizeof(job_t));
  if (!guard || !jobs) {
    if (jobs)
      vQueueDelete(jobs);
    if (guard)
      vSemaphoreDelete(guard);
    jobs = NULL;
    guard = NULL;
    return ESP_ERR_NO_MEM;
  }
  nvs_handle_t h;
  if (nvs_open("air_history", NVS_READONLY, &h) == ESP_OK) {
    uint8_t en = 1;
    uint16_t budget = 128;
    nvs_get_u8(h, "enabled", &en);
    nvs_get_u16(h, "budget", &budget);
    nvs_close(h);
    status.enabled = en;
    status.budget_mib = budget >= 4 && budget <= 512 ? budget : 128;
  }
  if (xTaskCreateWithCaps(worker, "air_archive", 8192, NULL, 2, NULL,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    vQueueDelete(jobs);
    jobs = NULL;
    vSemaphoreDelete(guard);
    guard = NULL;
    return ESP_ERR_NO_MEM;
  }
  snprintf(status.message, sizeof(status.message),
           "History ready / records begin with received favorite positions");
  return ESP_OK;
}
void aircraft_history_offer(const aircraft_target_t *t, int64_t receipt,
                            const char *provider,
                            aircraft_history_source_t source, bool favorite,
                            bool current) {
  if (!favorite || !current || !t || !t->position_valid ||
      !isfinite(t->latitude) || !isfinite(t->longitude) ||
      fabs(t->latitude) > 90 || fabs(t->longitude) > 180 || !jobs)
    return;
  job_t j = {.year = source == AH_SOURCE_SCHEDULED};
  if (!aircraft_history_make_record(&j.record, t, receipt, provider, source,
                                    favorite, current))
    return;
  memcpy(j.hex, j.record.hex, 8);
  if (xQueueSend(jobs, &j, 0) != pdTRUE) {
    xSemaphoreTake(guard, portMAX_DELAY);
    status.dropped++;
    snprintf(status.message, sizeof(status.message),
             "Archive queue full / some observations not saved");
    xSemaphoreGive(guard);
  }
}
static esp_err_t history_request(const char *hex, uint32_t page, bool year) {
  if (aircraft_history_init() != ESP_OK)
    return ESP_ERR_NO_MEM;
  job_t j = {.query = true, .page = page, .year = year};
  if (!ah_normalize(hex, j.hex))
    return ESP_ERR_INVALID_ARG;
  xSemaphoreTake(guard, portMAX_DELAY);
  j.generation = ++generation;
  latest = (aircraft_history_result_t){.loading = true,
                                       .page = page,
                                       .revision = j.generation,
                                       .year_archive = year};
  memcpy(latest.hex, j.hex, 8);
  xSemaphoreGive(guard);
  if (xQueueSendToFront(jobs, &j, 0) == pdTRUE)
    return ESP_OK;
  xSemaphoreTake(guard, portMAX_DELAY);
  latest.loading = false;
  latest.error = AH_IO;
  xSemaphoreGive(guard);
  return ESP_ERR_NO_MEM;
}
esp_err_t aircraft_history_request(const char *hex, uint32_t page) {
  return history_request(hex, page, false);
}
esp_err_t aircraft_history_request_year(const char *hex, uint32_t page) {
  return history_request(hex, page, true);
}
esp_err_t aircraft_history_maintenance(void) {
  if (!jobs)
    return ESP_ERR_INVALID_STATE;
  job_t j = {.maintenance = true};
  return xQueueSend(jobs, &j, 0) == pdTRUE ? ESP_OK : ESP_ERR_NO_MEM;
}
bool aircraft_history_copy(aircraft_history_result_t *out) {
  if (!guard || !out || xSemaphoreTake(guard, 0) != pdTRUE)
    return false;
  *out = latest;
  xSemaphoreGive(guard);
  return true;
}
bool aircraft_history_status(aircraft_history_status_t *out) {
  if (!guard || !out || xSemaphoreTake(guard, 0) != pdTRUE)
    return false;
  *out = status;
  xSemaphoreGive(guard);
  return true;
}
esp_err_t aircraft_history_configure(bool enabled, unsigned budget) {
  if (budget < 4 || budget > 512)
    return ESP_ERR_INVALID_ARG;
  if (aircraft_history_init() != ESP_OK)
    return ESP_ERR_NO_MEM;
  nvs_handle_t h;
  esp_err_t e = nvs_open("air_history", NVS_READWRITE, &h);
  if (e == ESP_OK) {
    e = nvs_set_u8(h, "enabled", enabled);
    if (e == ESP_OK)
      e = nvs_set_u16(h, "budget", budget);
    if (e == ESP_OK)
      e = nvs_commit(h);
    nvs_close(h);
  }
  if (e == ESP_OK) {
    xSemaphoreTake(guard, portMAX_DELAY);
    status.enabled = enabled;
    status.budget_mib = budget;
    status.paused = false;
    xSemaphoreGive(guard);
  }
  return e;
}
