#include "aircraft_service.h"
#include "aprs_service.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "logbook_service.h"
#include "maritime_service.h"
#include "network_gate.h"
#include "pota_service.h"
#include "radio_spots_service.h"
#include "satellite_service.h"
#include "sd_storage.h"
#include "solar_service.h"
#include "spotting_service.h"
#include "system_health.h"
#include "weather_service.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static SemaphoreHandle_t lock;
static system_health_snapshot_t latest;
static TaskHandle_t worker;
/* Hysteresis: warn below 12% free, recover above 16%. Never a health score. */
static bool low[3];
static const char *poll_state(int st) {
  static const char *s[] = {"Standby", "Loading", "Current", "Cached", "Error"};
  return st >= 0 && st < 5 ? s[st] : "Unavailable";
}
static void source(system_health_snapshot_t *s, unsigned i, const char *name,
                   const char *state, int64_t at, int error, const char *note) {
  health_source_t *r = &s->source[i];
  snprintf(r->name, sizeof(r->name), "%s", name);
  snprintf(r->state, sizeof(r->state), "%s", state);
  char stamp[40] = "Unavailable";
  if (at > 0) {
    time_t t = at;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S UTC", &tm);
  }
  snprintf(r->detail, sizeof(r->detail), "Timestamp: %s\nError: %s\n\n%.180s",
           stamp,
           error == ESP_OK && !strcmp(state, "Error")
               ? "Source error; code not exposed by summary"
               : esp_err_to_name(error),
           note);
  r->warning = strcmp(state, "Disabled") && strcmp(state, "Unconfigured") &&
               (error != ESP_OK || !strcmp(state, "Error") ||
                !strcmp(state, "Retrying"));
  if (at > 0 && time(NULL) >= at) {
    long long age = time(NULL) - at;
    snprintf(r->age, sizeof(r->age),
             age < 60     ? "%lld s / fetch or receipt"
             : age < 3600 ? "%lld min / fetch or receipt"
                          : "%lld h / fetch or receipt",
             age < 60     ? age
             : age < 3600 ? age / 60
                          : age / 3600);
  } else
    snprintf(r->age, sizeof(r->age), "%s",
             !strcmp(state, "Streaming") ? "Connected / quiet is valid"
                                         : "Tap for source details");
}
static void *health_alloc(size_t size) {
  void *p = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >
                size + 96 * 1024)
    p = heap_caps_calloc(1, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p;
}
static void collect(void *unused) {
  (void)unused;
  union scratch {
    weather_result_t weather;
    maritime_result_t maritime;
    solar_result_t solar;
    satellite_result_t satellite;
    sp_view_t spotting;
    radio_spots_result_t radio;
  } *b = health_alloc(sizeof(*b));
  if (!b) {
    worker = NULL;
    vTaskDelete(NULL);
    return;
  }
  system_health_snapshot_t *s = health_alloc(sizeof(*s));
  if (!s) {
    free(b);
    worker = NULL;
    vTaskDelete(NULL);
    return;
  }
  for (;;) {
    memset(s, 0, sizeof(*s));
    s->uptime_s = esp_timer_get_time() / 1000000;
    time_t utc_now = time(NULL);
    struct tm utc_tm;
    gmtime_r(&utc_now, &utc_tm);
    if (utc_now > 1700000000)
      strftime(s->utc, sizeof(s->utc), "UTC %H:%M:%S", &utc_tm);
    else
      snprintf(s->utc, sizeof(s->utc), "CLOCK UNSYNCED");
    unsigned caps[] = {MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT,
                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT};
    for (unsigned i = 0; i < 2; i++) {
      s->resource[i].total = heap_caps_get_total_size(caps[i]);
      s->resource[i].free = heap_caps_get_free_size(caps[i]);
      s->resource[i].valid = s->resource[i].total > 0;
    }
    sd_storage_status_t sd = {0};
    sd_storage_status(&sd);
    s->resource[2] = (health_resource_t){
        .total = sd.capacity_bytes,
        .free = sd.free_bytes,
        .valid = sd.mounted && sd.error == ESP_OK && sd.capacity_bytes > 0 &&
                 sd.free_bytes <= sd.capacity_bytes};
    s->sd_error = sd.error;
    for (unsigned i = 0; i < 3; i++)
      health_resource_warning(&s->resource[i], &low[i]);
    s->largest = heap_caps_get_largest_free_block(caps[0]);
    s->min_internal = heap_caps_get_minimum_free_size(caps[0]);
    s->waiters = network_gate_waiting();
    s->completed = network_gate_completed();
    snprintf(s->owner, sizeof(s->owner), "%s", network_gate_owner());
    wifi_ap_record_t ap = {0};
    s->wifi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    s->rssi = s->wifi ? ap.rssi : 0;
    snprintf(s->firmware, sizeof(s->firmware), "Firmware %s / reset reason %d",
             esp_app_get_description()->version, (int)esp_reset_reason());
    if (weather_service_copy_latest(&b->weather))
      source(s, 0, "Weather", poll_state(b->weather.status),
             b->weather.snapshot.fetched_at_utc, b->weather.last_error,
             "Timestamp is fetch time, not observation time.");
    aircraft_status_t as = 0;
    int64_t at = 0;
    uint32_t rev = 0;
    if (aircraft_service_peek(&as, &at, &rev))
      source(s, 1, "Aircraft", poll_state(as), at, 0,
             "Latest fetched traffic sample; not complete airspace coverage.");
    if (maritime_service_copy_latest(&b->maritime)) {
      int64_t receipt = 0;
      for (size_t i = 0;
           i < b->maritime.snapshot.vessel_count && i < MARITIME_MAX_VESSELS;
           i++)
        if (b->maritime.snapshot.vessels[i].position_received_at_utc > receipt)
          receipt = b->maritime.snapshot.vessels[i].position_received_at_utc;
      char note[160];
      snprintf(note, sizeof(note),
               "AIS sample, not full coverage. Last message UTC %lld. Latest "
               "position receipt UTC %lld.",
               (long long)b->maritime.snapshot.gateway.last_message_utc,
               (long long)receipt);
      source(s, 2, "Maritime / AIS",
             b->maritime.snapshot.provider_connected
                 ? "Limited"
                 : poll_state(b->maritime.status),
             receipt, b->maritime.last_error, note);
    }
    if (satellite_service_copy_latest(&b->satellite)) {
      uint32_t tle = satellite_service_tle_fetched_at();
      char note[144];
      if (tle && time(NULL) >= tle)
        snprintf(note, sizeof(note),
                 "TLE retrieved %lld h ago (not orbital epoch). Timestamp "
                 "is position calculation.",
                 (long long)(time(NULL) - tle) / 3600);
      else
        snprintf(note, sizeof(note),
                 "TLE retrieval time unavailable. Timestamp is position "
                 "calculation.");
      source(s, 3, "Satellites",
             b->satellite.snapshot.valid_count
                 ? "Computed"
                 : poll_state(b->satellite.status),
             b->satellite.snapshot.calculated_at_utc, b->satellite.last_error,
             note);
      if (tle && time(NULL) >= tle)
        snprintf(s->source[3].age, sizeof(s->source[3].age),
                 "TLE retrieved %lld h ago",
                 (long long)(time(NULL) - tle) / 3600);
    }
    if (solar_service_copy_latest(&b->solar))
      source(s, 4, "Solar", poll_state(b->solar.status),
             b->solar.snapshot.fetched_at_utc, b->solar.last_error,
             "Latest NOAA fetch time.");
    pota_status_t ps = 0;
    if (pota_service_peek(&ps, &at, &rev))
      source(s, 5, "POTA", poll_state(ps), at, 0,
             "Latest public spot sample; account history is separate.");
    radio_spots_status_t rs = 0;
    bool have = false;
    int64_t next = 0;
    if (radio_spots_service_peek_signal_reach(&rs, &at, &next, &have))
      source(s, 6, "Signal Reach",
             rs == RADIO_SPOTS_RATE_LIMITED ? "Rate limited" : poll_state(rs),
             at, 0, "Latest fetched reporting window; counts unchanged.");
    aprs_health_t ah = {0};
    if (aprs_service_health(&ah)) {
      char note[144];
      if (ah.next_retry > 0 && ah.next_retry > time(NULL))
        snprintf(note, sizeof(note),
                 "Stream liveness differs from report age. Worker retry in "
                 "%lld s. %.50s",
                 (long long)(ah.next_retry - time(NULL)), ah.message);
      else
        snprintf(note, sizeof(note),
                 "Stream liveness differs from report age. %.80s", ah.message);
      source(s, 7, "APRS-IS",
             !ah.enabled                         ? "Disabled"
             : ah.connected                      ? "Streaming"
             : ah.status == APRS_CONFIG_REQUIRED ? "Unconfigured"
             : ah.status == APRS_CONNECTING      ? "Connecting"
             : ah.status == APRS_ERROR           ? "Retrying"
             : ah.status == APRS_CACHED          ? "Cached"
                                                 : "Standby",
             ah.last_snapshot, ah.error, note);
      if (ah.connected)
        snprintf(s->source[7].age, sizeof(s->source[7].age),
                 "Connected / quiet is valid");
    }
    logbook_state_t log = {0};
    if (logbook_service_copy_state(&log))
      source(s, 8, "Logbook / history",
             log.status == LOGBOOK_NO_SD     ? "No microSD"
             : log.last_error                ? "Error"
             : log.status == LOGBOOK_READY   ? "Local"
             : log.status == LOGBOOK_LOADING ? "Loading"
                                             : "Standby",
             0, log.last_error, log.message);
    sp_filter_t f;
    sp_filter_default(&f);
    if (spotting_service_view(&f, 0, false, NULL, 0, &b->spotting)) {
      static const char *states[] = {
          "Unconfigured", "Connecting", "Streaming",    "Limited", "Stale",
          "Disconnected", "Error",      "Rate limited", "Empty"};
      for (unsigned j = 0; j < 2; j++) {
        unsigned k = j == 0 ? 0 : 1;
        sp_source_status_t *r = &b->spotting.sources[k];
        source(s, 9 + j, j == 0 ? "Cluster spots" : "Spotting / PSK",
               !b->spotting.source_enabled[k]
                   ? "Disabled"
                   : states[r->state <= SP_EMPTY ? r->state : SP_ERROR],
               r->last_receipt, r->state == SP_ERROR ? ESP_FAIL : ESP_OK,
               r->scope);
      }
      if (b->spotting.save_error)
        snprintf(s->warning, sizeof(s->warning), "Spotting save failed: %s",
                 esp_err_to_name(b->spotting.save_error));
    }
    for (unsigned i = 0; i < HEALTH_SOURCES; i++)
      if (!s->source[i].name[0])
        source(s, i,
               (const char *[]){"Weather", "Aircraft", "Maritime / AIS",
                                "Satellites", "Solar", "POTA", "Signal Reach",
                                "APRS-IS", "Logbook / history", "Cluster spots",
                                "Spotting / PSK"}[i],
               "Standby", 0, 0,
               "No snapshot available; no request was initiated.");
    if (!s->warning[0])
      for (unsigned i = 0; i < 3; i++)
        if (low[i]) {
          snprintf(s->warning, sizeof(s->warning), "Low free %s",
                   (const char *[]){"internal heap", "PSRAM", "microSD"}[i]);
          break;
        }
    if (!s->warning[0])
      for (unsigned i = 0; i < HEALTH_SOURCES; i++)
        if (s->source[i].warning) {
          snprintf(s->warning, sizeof(s->warning),
                   "%s / source error; tap for details", s->source[i].name);
          break;
        }
    xSemaphoreTake(lock, portMAX_DELAY);
    latest = *s;
    xSemaphoreGive(lock);
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}
bool system_health_collect_start(void) {
  if (worker)
    return true;
  if (!lock)
    lock = xSemaphoreCreateMutex();
  if (!lock)
    return false;
  return xTaskCreate(collect, "health", 6144, NULL, 1, &worker) == pdPASS;
}
bool system_health_copy(system_health_snapshot_t *out) {
  if (!lock || xSemaphoreTake(lock, 0) != pdTRUE)
    return false;
  *out = latest;
  xSemaphoreGive(lock);
  return out->resource[0].total > 0;
}
