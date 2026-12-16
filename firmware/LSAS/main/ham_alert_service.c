#include "ham_alert_service.h"
#include "audio_alert.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "logbook_service.h"
#include "nvs.h"
#include "radio_spots_service.h"
#include "sd_storage.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#define HISTORY_MAX 128
#define DISK_MAGIC 0x48414D32U
typedef struct {
  char identity[20];
  aprs_track_point_t point;
} history_record_t;
typedef struct {
  uint32_t magic, size, checksum;
  ham_alert_state_t state;
} disk_t;
typedef struct {
  uint32_t magic, count, checksum;
  history_record_t entries[HISTORY_MAX];
} history_t;
typedef struct {
  char identity[20];
  double lat, lon, home_lat, home_lon;
  int64_t at;
} aprs_job_t;
static SemaphoreHandle_t mutex;
static QueueHandle_t queue, spot_queue;
static StaticQueue_t spot_queue_control;
typedef struct { ham_alert_t event; bool sound, pota; } spot_job_t;
static atomic_uint spot_queue_drops;
static ham_alert_result_t *result_storage;
#define latest (*result_storage)
static history_t *history;
static bool dirty, config_dirty, history_dirty;
static atomic_bool fences_reset_pending;
static bool worker_started, legacy_loaded;
static atomic_bool external_watches;
static int64_t last_sound_ms = -60000;
static uint32_t notification_revision;
static ham_alert_t notification;
static bool notification_muted;
static bool sound_due(bool requested) {
 int64_t now=esp_timer_get_time()/1000;
 if(!requested||now-last_sound_ms<60000)return false;
 last_sound_ms=now;return true;
}
/* One shared inbox/audio worker owns alert mutation. Spotting never loses an
 * event merely because a UI reader or SD snapshot briefly owns the mutex. */
static void take(void);
static void give(void);
static void process_spot(const spot_job_t *job) {
  take();
  time_t now=time(NULL);
  bool accepted=false;
  unsigned before=ham_alert_unread(&latest.state);
  uint32_t revision=latest.state.revision;
  const ham_alert_t *p=&job->event;
  if (job->pota) ham_alert_pota_event(&latest.state,p->identity,p->context,p->band,p->mode,p->observed_at,now);
  else accepted=ham_alert_offer_spot(&latest.state,p->id,p->identity,p->context,p->band,p->mode,p->observed_at,now);
  if (revision!=latest.state.revision) dirty=true;
  struct tm local;
  bool muted=!localtime_r(&now,&local)||ham_alert_quiet(&latest.state.config,local.tm_hour);
  if (accepted) {
    for(unsigned i=0;i<latest.state.count;i++) if(latest.state.entries[i].id==p->id) notification=latest.state.entries[i];
    notification_revision++; notification_muted=muted;
  } else if (!job->pota) latest.dropped_spots++;
  bool sound=sound_due(latest.state.config.sound&&!muted&&(job->pota ? ham_alert_unread(&latest.state)>before : accepted&&job->sound));
  give();
  if(sound)audio_alert_play_horn();
}
static uint32_t checksum(const void *p, size_t n) {
  const uint8_t *b = p;
  uint32_t h = 2166136261U;
  for (size_t i = 0; i < n; i++)
    h = (h ^ b[i]) * 16777619U;
  return h;
}
static void take(void) { xSemaphoreTake(mutex, portMAX_DELAY); }
static void give(void) { xSemaphoreGive(mutex); }
static double distance(double a, double b, double c, double d) {
  double r = .017453292519943295;
  double q = sin((c - a) * r / 2), z = sin((d - b) * r / 2);
  double h = q * q + cos(a * r) * cos(c * r) * z * z;
  if (h > 1)
    h = 1;
  return 6371 * 2 * asin(sqrt(h));
}
static void load(disk_t *disk) {
  ham_alert_config_t config = latest.state.config;
  nvs_handle_t h;
  if (nvs_open("ham_alerts", NVS_READONLY, &h) == ESP_OK) {
    ham_alert_config_t saved;
    size_t size = sizeof(saved);
    if (nvs_get_blob(h, "rules_v1", &saved, &size) == ESP_OK &&
        size == sizeof(saved) && ham_alert_config_valid(&saved)) {
      config = saved;
      take();
      latest.preferences_saved = true;
      give();
    }
    nvs_close(h);
  }
  take();
  if (!config_dirty)
    latest.state.config = config;
  else
    config = latest.state.config;
  give();
  if (sd_storage_read_blob("cache/ham_alert_inbox_v1.bin", disk,
                           sizeof(*disk)) != ESP_OK ||
      disk->magic != DISK_MAGIC || disk->size != sizeof(*disk) ||
      disk->checksum != checksum(&disk->state, sizeof(disk->state)) ||
      disk->state.count > HAM_ALERT_MAX)
    return;
  for (unsigned i = 0; i < disk->state.count; i++) {
    ham_alert_t *a = &disk->state.entries[i];
    if (a->kind >= HAM_ALERT_KIND_COUNT ||
        !memchr(a->identity, 0, sizeof(a->identity)) ||
        !memchr(a->context, 0, sizeof(a->context)) ||
        !memchr(a->band, 0, sizeof(a->band)) ||
        !memchr(a->mode, 0, sizeof(a->mode)))
      return;
  }
  take();
  if (config_dirty)
    config = latest.state.config;
  latest.state = disk->state;
  latest.inbox_available = true;
  latest.state.config = config;
  memset(latest.state.fences, 0, sizeof(latest.state.fences));
  latest.state.solar_initialized = false;
  give();
}
static void worker(void *unused) {
  (void)unused;
  radio_spots_result_t *spots =
      heap_caps_calloc(1, sizeof(*spots), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  pota_result_t *pota =
      heap_caps_calloc(1, sizeof(*pota), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  logbook_stats_t *stats =
      heap_caps_calloc(1, sizeof(*stats), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  disk_t *disk =
      heap_caps_calloc(1, sizeof(*disk), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!spots || !pota || !stats || !disk) {
    free(spots);
    free(pota);
    free(stats);
    free(disk);
    take();
    latest.save_error = ESP_ERR_NO_MEM;
    give();
    vTaskDeleteWithCaps(NULL);
    return;
  }
  history_t *initial_history = heap_caps_calloc(
      1, sizeof(*history), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!initial_history) {
    free(spots);
    free(pota);
    free(stats);
    free(disk);
    take();
    latest.save_error = ESP_ERR_NO_MEM;
    give();
    vTaskDeleteWithCaps(NULL);
    return;
  }
  take();
  history = initial_history;
  give();
  load(disk);
  take();legacy_loaded=true;give();
  if (radio_spots_service_grid_alerts_enabled() !=
      ((latest.state.config.rules & 1U) != 0))
    radio_spots_service_set_grid_alerts((latest.state.config.rules & 1U) != 0);
  history_t *saved =
      heap_caps_calloc(1, sizeof(*saved), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (saved &&
      sd_storage_read_blob("cache/aprs_favorite_history_v1.bin", saved,
                           sizeof(*saved)) == ESP_OK &&
      saved->magic == DISK_MAGIC && saved->count <= HISTORY_MAX &&
      saved->checksum == checksum(saved->entries, sizeof(saved->entries))) {
    bool valid = true;
    for (unsigned i = 0; i < saved->count; i++) {
      history_record_t *p = &saved->entries[i];
      if (!memchr(p->identity, 0, 20) || !isfinite(p->point.latitude) ||
          fabs(p->point.latitude) > 90 || !isfinite(p->point.longitude) ||
          fabs(p->point.longitude) > 180 || p->point.heard_at_utc <= 0)
        valid = false;
    }
    if (valid) {
      take();
      *history = *saved;
      latest.history_available = true;
      give();
    }
  }
  int64_t next = 0, last_save = 0, last_history = 0;
  while (true) {
    spot_job_t spot;
    for(unsigned i=0;i<8&&xQueueReceive(spot_queue,&spot,0)==pdTRUE;i++) process_spot(&spot);
    if (atomic_exchange(&fences_reset_pending, false)) {
      xQueueReset(queue);
      take();
      memset(latest.state.fences, 0, sizeof(latest.state.fences));
      give();
    }
    aprs_job_t job;
    if (xQueueReceive(queue, &job, pdMS_TO_TICKS(250)) == pdTRUE) {
      aprs_observation_t o = {.has_position = true,
                              .latitude = job.lat,
                              .longitude = job.lon,
                              .heard_at_utc = job.at};
      snprintf(o.identity, sizeof(o.identity), "%s", job.identity);
      take();
      uint32_t rev = latest.state.revision;
      unsigned before_aprs = ham_alert_unread(&latest.state);
      ham_alert_aprs(&latest.state, &o,
                     distance(job.home_lat, job.home_lon, job.lat, job.lon),
                     time(NULL));
      if (latest.state.revision != rev)
        dirty = true;
      bool duplicate = false;
      for (unsigned i = 0; i < history->count; i++)
        if (!strcasecmp(history->entries[i].identity, job.identity) &&
            history->entries[i].point.heard_at_utc == job.at)
          duplicate = true;
      if (!duplicate) {
        if (history->count == HISTORY_MAX) {
          memmove(history->entries, history->entries + 1,
                  (HISTORY_MAX - 1) * sizeof(history->entries[0]));
          history->count--;
        }
        history_record_t *p = &history->entries[history->count++];
        snprintf(p->identity, 20, "%s", job.identity);
        p->point = (aprs_track_point_t){job.lat, job.lon, job.at};
        history_dirty = true;
        latest.history_pending = true;
      }
      struct tm local;
      time_t wall = time(NULL);
      bool alert_sound = latest.state.config.sound &&
                         ham_alert_unread(&latest.state) > before_aprs &&
                         localtime_r(&wall, &local) &&
                         !ham_alert_quiet(&latest.state.config, local.tm_hour);
      alert_sound=sound_due(alert_sound);
      give();
      if (alert_sound) audio_alert_play_horn();
    }
    int64_t now = time(NULL);
    if (now > 1704067200 && now >= next) {
      bool sp = radio_spots_service_copy_latest(spots),
           po = pota_service_copy_latest(pota);
      solar_result_t solar;
      bool so = solar_service_copy_latest(&solar);
      logbook_state_t ls;
      bool st = logbook_service_copy_state(&ls) && ls.status == LOGBOOK_READY &&
                logbook_service_copy_stats(stats);
      take();
      bool grid_preference = radio_spots_service_grid_alerts_enabled();
      if (!config_dirty &&
          grid_preference != ((latest.state.config.rules & 1U) != 0)) {
        if (grid_preference)
          latest.state.config.rules |= 1U;
        else
          latest.state.config.rules &= ~1U;
        dirty = config_dirty = true;
      }
      uint32_t rev = latest.state.revision;
      unsigned before = ham_alert_unread(&latest.state);
      uint32_t saved_rules=latest.state.config.rules;
      if(atomic_load(&external_watches))latest.state.config.rules&=~((1U<<HAM_ALERT_WATCHED)|(1U<<HAM_ALERT_POTA));
      ham_alert_evaluate(&latest.state, sp ? spots : NULL, st ? stats : NULL,
                         po ? pota : NULL, so ? &solar : NULL, now);
      latest.state.config.rules=saved_rules;
      if (rev != latest.state.revision)
        dirty = true;
      struct tm local;
      time_t wall = (time_t)now;
      bool sound = latest.state.config.sound &&
                   ham_alert_unread(&latest.state) > before &&
                   localtime_r(&wall, &local) &&
                   !ham_alert_quiet(&latest.state.config, local.tm_hour);
      sound=sound_due(sound);
      give();
      if(sound)audio_alert_play_horn();
      next = now + 10;
    }
    take();
    bool save = dirty && (now - last_save >= 30 ||
                          (config_dirty && now - last_save >= 2));
    bool save_config = save && config_dirty;
    if (save) {
      disk->magic = DISK_MAGIC;
      disk->size = sizeof(*disk);
      disk->state = latest.state;
      disk->checksum = checksum(&disk->state, sizeof(disk->state));
      dirty = config_dirty = false;
      latest.saving = true;
    }
    bool save_history = saved && history_dirty && now - last_history >= 60;
    if (save_history) {
      *saved = *history;
      saved->magic = DISK_MAGIC;
      saved->checksum = checksum(saved->entries, sizeof(saved->entries));
      history_dirty = false;
    }
    give();
    if (save) {
      esp_err_t config_error = ESP_OK;
      if (save_config) {
        nvs_handle_t h;
        config_error = nvs_open("ham_alerts", NVS_READWRITE, &h);
        if (config_error == ESP_OK) {
          config_error = nvs_set_blob(h, "rules_v1", &disk->state.config,
                                      sizeof(disk->state.config));
          if (config_error == ESP_OK)
            config_error = nvs_commit(h);
          nvs_close(h);
        }
        if (config_error == ESP_OK &&
            radio_spots_service_grid_alerts_enabled() !=
                ((disk->state.config.rules & 1U) != 0))
          config_error = radio_spots_service_set_grid_alerts(
              (disk->state.config.rules & 1U) != 0);
      }
      esp_err_t inbox_error = sd_storage_write_blob(
          "cache/ham_alert_inbox_v1.bin", disk, sizeof(*disk));
      take();
      if (save_config) {
        latest.save_error = config_error;
        latest.preferences_saved = config_error == ESP_OK;
      }
      latest.inbox_available = inbox_error == ESP_OK;
      if (config_error != ESP_OK) {
        dirty = true;
        config_dirty = true;
      }
      if (inbox_error != ESP_OK)
        dirty = true;
      latest.saving = config_dirty;
      give();
      last_save = now;
    }
    if (save_history) {
      esp_err_t e = sd_storage_write_blob("cache/aprs_favorite_history_v1.bin",
                                          saved, sizeof(*saved));
      take();
      latest.history_available = e == ESP_OK;
      latest.history_pending = (e != ESP_OK);
      if (e != ESP_OK)
        history_dirty = true;
      give();
      last_history = now;
    }
  }
}
esp_err_t ham_alert_service_start(void) {
  if (mutex)
    return worker_started ? ESP_OK : ESP_ERR_INVALID_STATE;
  mutex = xSemaphoreCreateMutex();
  queue = xQueueCreate(16, sizeof(aprs_job_t));
  uint8_t *spot_storage=heap_caps_calloc(16,sizeof(spot_job_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(spot_storage) spot_queue=xQueueCreateStatic(16,sizeof(spot_job_t),spot_storage,&spot_queue_control);
  if (!mutex || !queue || !spot_queue)
    return ESP_ERR_NO_MEM;
  result_storage = heap_caps_calloc(1, sizeof(*result_storage),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!result_storage)
    return ESP_ERR_NO_MEM;
  ham_alert_defaults(&latest.state.config);
  if (radio_spots_service_grid_alerts_enabled())
    latest.state.config.rules |= 1U << HAM_ALERT_GRID;
  worker_started =
      xTaskCreateWithCaps(worker, "ham_alerts", 10240, NULL, 1, NULL,
                          MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) == pdPASS;
  if (!worker_started)
    latest.save_error = ESP_ERR_NO_MEM;
  return worker_started ? ESP_OK : ESP_ERR_NO_MEM;
}
bool ham_alert_service_copy(ham_alert_result_t *out) {
  if (!out || !result_storage || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  *out = latest;
  xSemaphoreGive(mutex);
  return true;
}
esp_err_t ham_alert_service_configure(const ham_alert_config_t *c) {
  if (!ham_alert_config_valid(c) || !result_storage || !mutex ||
      !worker_started)
    return ESP_ERR_INVALID_ARG;
  if (xSemaphoreTake(mutex, 0) != pdTRUE)
    return ESP_ERR_TIMEOUT;
  latest.state.config = *c;
  memset(latest.state.fences, 0, sizeof(latest.state.fences));
  latest.state.solar_initialized = false;
  dirty = config_dirty = true;
  latest.saving = true;
  xSemaphoreGive(mutex);
  return ESP_OK;
}
void ham_alert_service_mark(uint32_t id, bool dismiss) {
  if (!result_storage || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return;
  for (unsigned i = 0; i < latest.state.count; i++)
    if (!id || latest.state.entries[i].id == id) {
      latest.state.entries[i].read = true;
      if (dismiss)
        latest.state.entries[i].dismissed = true;
      dirty = true;
      latest.state.revision++;
    }
  give();
}
void ham_alert_service_aprs(const aprs_observation_t *o, double lat,
                            double lon) {
  int64_t now = time(NULL);
  if (!queue || !worker_started || !o || !o->has_position ||
      now <= 1704067200 || o->heard_at_utc <= 0 || o->heard_at_utc > now + 30 ||
      now - o->heard_at_utc > 300 || !isfinite(o->latitude) ||
      !isfinite(o->longitude) || fabs(o->latitude) > 90 ||
      fabs(o->longitude) > 180 || !isfinite(lat) || !isfinite(lon) ||
      fabs(lat) > 90 || fabs(lon) > 180)
    return;
  aprs_job_t j = {.lat = o->latitude,
                  .lon = o->longitude,
                  .home_lat = lat,
                  .home_lon = lon,
                  .at = o->heard_at_utc};
  snprintf(j.identity, 20, "%s", o->identity);
  if (xQueueSend(queue, &j, 0) != pdTRUE && mutex &&
      xSemaphoreTake(mutex, 0) == pdTRUE) {
    latest.dropped_aprs++;
    give();
  }
}
bool ham_alert_service_track(const char *id, aprs_track_t *out) {
  if (!id || !out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  if (!history) {
    give();
    return false;
  }
  memset(out, 0, sizeof(*out));
  for (unsigned i = 0; i < history->count; i++)
    if (!strcasecmp(history->entries[i].identity, id)) {
      if (out->count == APRS_TRACK_MAX) {
        memmove(out->points, out->points + 1,
                (APRS_TRACK_MAX - 1) * sizeof(out->points[0]));
        out->count--;
      }
      out->points[out->count++] = history->entries[i].point;
    }
  give();
  return out->count > 0;
}

void ham_alert_service_reset_aprs(void) {
  atomic_store(&fences_reset_pending, true);
}

bool ham_alert_service_get_config(ham_alert_config_t *c) {
  if (!c || !result_storage || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  *c = latest.state.config;
  give();
  return true;
}
bool ham_alert_service_summary(unsigned *unread) {
  if (!unread || !result_storage || !mutex ||
      xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  *unread = ham_alert_unread(&latest.state);
  give();
  return true;
}

bool ham_alert_service_legacy_ready(ham_alert_config_t *c){if(!c||!mutex||xSemaphoreTake(mutex,0)!=pdTRUE)return false;bool ok=legacy_loaded;if(ok)*c=latest.state.config;give();return ok;}
void ham_alert_service_external_watches(bool ready){atomic_store(&external_watches,ready);}
bool ham_alert_service_spot(uint32_t id,const char *call,const char *context,const char *band,const char *mode,int64_t event,bool requested_sound){
 if(!spot_queue||!worker_started||!id||!call||!context||!band||!mode)return false;
 spot_job_t job={.event={.id=id,.observed_at=event},.sound=requested_sound};
 snprintf(job.event.identity,sizeof(job.event.identity),"%s",call);
 snprintf(job.event.context,sizeof(job.event.context),"%s",context);
 snprintf(job.event.band,sizeof(job.event.band),"%s",band);
 snprintf(job.event.mode,sizeof(job.event.mode),"%s",mode);
 if(xQueueSend(spot_queue,&job,0)==pdTRUE)return true;
 atomic_fetch_add(&spot_queue_drops,1);return false;
}
bool ham_alert_service_notification(uint32_t *revision,ham_alert_t *event,bool *muted){if(!revision||!event||!muted||!mutex||xSemaphoreTake(mutex,0)!=pdTRUE)return false;*revision=notification_revision;*event=notification;*muted=notification_muted;give();return true;}
void ham_alert_service_pota_event(const char *call,const char *park,const char *band,const char *mode,int64_t event){
 if(!spot_queue||!worker_started||!call||!park||!band||!mode)return;
 spot_job_t job={.event={.observed_at=event},.pota=true};
 snprintf(job.event.identity,sizeof(job.event.identity),"%s",call);
 snprintf(job.event.context,sizeof(job.event.context),"%s",park);
 snprintf(job.event.band,sizeof(job.event.band),"%s",band);
 snprintf(job.event.mode,sizeof(job.event.mode),"%s",mode);
 if(xQueueSend(spot_queue,&job,0)!=pdTRUE)atomic_fetch_add(&spot_queue_drops,1);
}
