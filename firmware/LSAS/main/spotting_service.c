#include "spotting_service.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "ham_alert_service.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "network_gate.h"
#include "nvs.h"
#include "pota_service.h"
#include "radio_spots_service.h"
#include "sd_storage.h"
#include "spotting_codec.h"
#include "spotting_memory.h"
#include "spotting_parser.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define TAG "spotting"
typedef struct {
  unsigned kind;
  uint32_t id;
  sp_watch_t watch;
  sp_config_t config;
} command_t;
static SemaphoreHandle_t mutex;
static QueueHandle_t commands, ingest;
static StaticQueue_t ingest_control;
static sp_model_t *model;
/* Worker-only IO is neither DMA nor cache-disabled data. Keep these bytes out
 * of the internal NVS-capable task stack. */
static struct {
  uint8_t input[2048];
  sp_report_t report;
} *worker_io;
/* Query scratch belongs in PSRAM, not on the LVGL task's small stack. All
 * users hold mutex, so one bounded workspace covers table/count queries. */
static struct {
  uint64_t ids[SP_REPORT_MAX];
  uint16_t seen[SP_REPORT_MAX];
} *queries;
static sp_config_t config;
static sp_source_status_t sources[3];
static feed_timing_t cluster_timing, poll_timing[2];
static bool ready, running, dirty, saving, history_available, readonly,
    history_dirty, history_readonly;
static _Atomic esp_err_t save_error;
static uint32_t generation, history_generation, history_revision;
static char message[128];
static atomic_uint queue_drops;
static atomic_bool wifi_ready;
static atomic_uint pota_batch_revision, pota_batch_count;
static atomic_bool pota_batch_empty;
static atomic_llong pota_batch_utc;
static int connection = -1;
static uint32_t session, sequence;
static uint64_t session_ms;
static int64_t session_utc;
static sp_stream_t stream;
static bool logged, authenticated, auth_reported;
static unsigned connect_reason;
static uint32_t rx_total;
static int last_receive_error, last_resolve_error, last_connect_error;
static uint32_t parser_bad;
static uint64_t ms(void) { return esp_timer_get_time() / 1000; }
const char *spotting_source_name(unsigned source) {
  const char *names[] = {
      "Unknown", "Cluster",      "PSK",      "Cluster+PSK",
      "POTA",    "Cluster+POTA", "PSK+POTA", "Cluster+PSK+POTA"};
  return names[source <= 7 ? source : 0];
}
static bool valid_config(const sp_config_t *c) {
  if (!c || !memchr(c->host, 0, 96) || !memchr(c->login, 0, 20) || !c->port ||
      !c->host[0])
    return false;
  for (const char *p = c->host; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '.' || *p == '-'))
      return false;
  char call[20];
  return !c->cluster_enabled || sp_call(call, c->login);
}
static bool alert(void *ctx, const sp_watch_t *w, const sp_report_t *p,
                  uint32_t id) {
  (void)ctx;
  char context[64];
  snprintf(context, sizeof(context), "%.3f MHz %s / %s / %.19s",
           p->hz / 1000000., sp_mode_name(p->mode),
           spotting_source_name(p->source), p->reporter);
  bool ok =
      ham_alert_service_spot(id, p->call, context, sp_band_name(p->band),
                             sp_mode_name(p->mode), p->event_utc, w->sound);
  if (ok)
    sp_evidence_add(model, w->id, id, p);
  return ok;
}
static void ingest_record(sp_report_t *p) {
  unsigned source = p->source == SP_CLUSTER      ? 0
                    : p->source == SP_PSK_SOURCE ? 1
                                                 : 2;
  int64_t utc = time(NULL);
  uint64_t mono = ms();
  if (p->source == SP_CLUSTER &&
      (mono - session_ms < 15000 ||
       ((p->flags & SP_EVENT) && p->event_utc < session_utc)))
    p->flags |= SP_BASELINE;
  xSemaphoreTake(mutex, portMAX_DELAY);
  if (p->source == SP_POTA &&
      (!(p->flags & SP_EVENT) || p->event_utc > utc + 30))
    p->flags |= SP_BASELINE;
  bool enabled = p->source == SP_CLUSTER      ? config.cluster_enabled
                 : p->source == SP_PSK_SOURCE ? config.psk_enabled
                                              : config.pota_enabled;
  unsigned old_head = model->evidence_head, old_count = model->evidence_count;
  if (enabled && sp_ingest(model, p, utc, mono, ready ? alert : NULL, NULL)) {
    sources[source].reports++;
    sources[source].last_receipt = utc;
    if (p->event_utc > sources[source].last_event)
      sources[source].last_event = p->event_utc;
    sources[source].state = source ? SP_LIMITED : SP_CONNECTED;
  }
  if (old_head != model->evidence_head || old_count != model->evidence_count) {
    history_dirty = true;
    history_revision++;
  }
  if (p->source == SP_POTA && ready && (p->flags & SP_EVENT) &&
      !(p->flags & (SP_BASELINE | SP_CACHED | SP_FUTURE)))
    ham_alert_service_pota_event(p->call, p->park, sp_band_name(p->band),
                                 sp_mode_name(p->mode), p->event_utc);
  xSemaphoreGive(mutex);
}
static void line(void *ctx, const char *text) {
  (void)ctx;
  if (!authenticated && stream.lines < 6)
    ESP_LOGI(TAG, "Cluster banner: %.96s", text);
  if (strstr(text, "Hello ") && strstr(text, "this is"))
    authenticated = true;
  if (!strncmp(text, "DX de ", 6)) {
    sp_report_t report;
    if (sp_parse_dx(text, time(NULL), ms(), session, ++sequence, &report)) {
      authenticated = true;
      ingest_record(&report);
    } else
      stream.malformed++;
  }
}
static void send_bytes(void *ctx, const uint8_t *p, size_t n) {
  (void)ctx;
  if (connection >= 0) {
    ssize_t sent = send(connection, p, n, 0);
    if (sent != (ssize_t)n) {
      ESP_LOGW(TAG, "Cluster send failed: requested=%u result=%d errno=%d",
               (unsigned)n, (int)sent, errno);
      shutdown(connection, SHUT_RDWR);
    }
  }
}
static void close_socket(void) {
  if (connection >= 0) {
    ESP_LOGI(TAG,
             "Closing cluster: session=%lu logged=%u auth=%u rx_total=%lu "
             "read_errno=%d",
             (unsigned long)session, logged, authenticated,
             (unsigned long)rx_total, last_receive_error);
    close(connection);
    connection = -1;
    network_gate_stream_release();
  }
  logged = authenticated = auth_reported = false;
  parser_bad += stream.malformed + stream.overlong;
  memset(&stream, 0, sizeof(stream));
}
static bool connect_socket(const sp_config_t *c) {
  last_resolve_error = last_connect_error = 0;
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
          64 * 1024 ||
      heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
          12 * 1024) {
    connect_reason = 1;
    return false;
  }
  connect_reason = 0;
  if (!network_gate_stream_claim()) {
    connect_reason = 2;
    return false;
  }
  struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM},
                  *addresses = NULL;
  char port[8];
  snprintf(port, sizeof(port), "%u", c->port);
  bool ok = false;
  /* DNS may block inside lwIP. Resolve before admission so it cannot hold
   * Weather/AIS/APRS's HTTP/TLS gate while waiting for a resolver response. */
  last_resolve_error = getaddrinfo(c->host, port, &hints, &addresses);
  if (last_resolve_error || !addresses) {
    ESP_LOGW(TAG, "Cluster address lookup failed: resolver=%d errno=%d",
             last_resolve_error, errno);
    connect_reason = 4;
    network_gate_stream_release();
    return false;
  }
  if (!network_gate_acquire_named("SPOTTING CONNECT", pdMS_TO_TICKS(1000))) {
    connect_reason = 3;
    freeaddrinfo(addresses);
    network_gate_stream_release();
    return false;
  }
  {
    connection = socket(addresses->ai_family, SOCK_STREAM, 0);
    if (connection >= 0) {
      fcntl(connection, F_SETFL, O_NONBLOCK);
      int bytes = 4096, keep = 1;
      struct timeval io_timeout = {.tv_usec = 100000};
      setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &io_timeout,
                 sizeof(io_timeout));
      setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, &io_timeout,
                 sizeof(io_timeout));
      setsockopt(connection, SOL_SOCKET, SO_KEEPALIVE, &keep, sizeof(keep));
      setsockopt(connection, SOL_SOCKET, SO_RCVBUF, &bytes, sizeof(bytes));
      int rc = connect(connection, addresses->ai_addr, addresses->ai_addrlen);
      if (rc != 0)
        last_connect_error = errno;
      if (rc == 0)
        ok = true;
      else if (errno == EINPROGRESS) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(connection, &fds);
        struct timeval wait = {.tv_sec = 2};
        int polled = select(connection + 1, NULL, &fds, NULL, &wait);
        if (polled > 0) {
          int error = 0;
          socklen_t size = sizeof(error);
          int option =
              getsockopt(connection, SOL_SOCKET, SO_ERROR, &error, &size);
          ok = !option && !error;
          last_connect_error = option ? errno : error;
        } else
          last_connect_error = polled == 0 ? ETIMEDOUT : errno;
      }
    } else {
      connect_reason = 5;
      last_connect_error = errno;
    }
    freeaddrinfo(addresses);
  }
  network_gate_release();
  if (!ok) {
    if (connect_reason != 5)
      connect_reason = 6;
    ESP_LOGW(TAG, "Cluster socket/connect failed: stage=%u errno=%d",
             connect_reason, last_connect_error);
    if (connection >= 0) {
      close(connection);
      connection = -1;
    }
    network_gate_stream_release();
    return false;
  }
  memset(&stream, 0, sizeof(stream));
  session++;
  session_ms = ms();
  session_utc = time(NULL);
  last_receive_error = 0;
  ESP_LOGI(TAG, "Cluster TCP connected: host=%s port=%u session=%lu", c->host,
           c->port, (unsigned long)session);
  logged = authenticated = auth_reported = false;
  return true;
}
/* Poll readiness before receiving, as remote socket shims need not propagate
 * MSG_DONTWAIT errno consistently. EOF is meaningful only after readiness. */
static bool login_expired(uint64_t current_ms, uint64_t started_ms) {
  return current_ms >= started_ms && current_ms - started_ms > 20000;
}
static int read_cluster(uint8_t *input, size_t capacity) {
  fd_set readers;
  FD_ZERO(&readers);
  FD_SET(connection, &readers);
  struct timeval wait = {0};
  int available = select(connection + 1, &readers, NULL, NULL, &wait);
  if (!available || (available < 0 && errno == EINTR))
    return -2;
  if (available < 0)
    return -1;
  return recv(connection, input, capacity, 0);
}
static void defaults(void) {
  memset(&config, 0, sizeof(config));
  config.psk_enabled = config.pota_enabled = true;
  config.port = 7300;
  snprintf(config.host, 96, "dxc.hamserve.uk");
  char call[20] = {0};
  radio_spots_service_get_station_callsign(call, sizeof(call));
  if (sp_call(config.login, call)) {
    if (strlen(call) < 17)
      snprintf(config.login, 20, "%.16s-12", call);
    config.cluster_enabled = true;
  }
  config.revision = 1;
}
static void cluster_scope(void) {
  snprintf(sources[0].scope, sizeof(sources[0].scope),
           "%.48s:%u / read-only; upstream filters unknown", config.host,
           config.port);
}
static bool apply_source_config(const sp_config_t *incoming) {
  sp_config_t normalized = *incoming;
  char call[20];
  if (sp_call(call, normalized.login))
    snprintf(normalized.login, sizeof(normalized.login), "%s", call);
  bool reconnect = strcmp(config.host, normalized.host) ||
                   config.port != normalized.port ||
                   strcmp(config.login, normalized.login) ||
                   config.cluster_enabled != normalized.cluster_enabled;
  uint32_t next = config.revision + 1;
  if (!next)
    next = 1;
  config = normalized;
  config.revision = next;
  cluster_scope();
  if (reconnect) {
    sources[0].problem = SP_PROBLEM_NONE;
    sources[0].state = config.cluster_enabled ? SP_CONNECTING : SP_UNCONFIGURED;
  }
  save_error = ESP_OK;
  dirty = true;
  model->revision++;
  return reconnect;
}
static bool read_nvs(nvs_handle_t h, const char *key, uint8_t *bytes,
                     size_t *n) {
  size_t size = 0;
  if (nvs_get_blob(h, key, NULL, &size) != ESP_OK || size > SP_RULE_BYTES ||
      size < 16)
    return false;
  *n = size;
  return nvs_get_blob(h, key, bytes, n) == ESP_OK;
}
static bool save_rules(uint8_t *bytes) {
  size_t n =
      sp_rules_encode(bytes, SP_RULE_BYTES, &config, model, generation + 1);
  if (!n)
    return false;
  nvs_handle_t h;
  esp_err_t e = nvs_open("spotting", NVS_READWRITE, &h);
  if (e != ESP_OK) {
    save_error = e;
    return false;
  }
  const char *key = (generation + 1) & 1 ? "watch_a" : "watch_b";
  e = nvs_set_blob(h, key, bytes, n);
  if (e == ESP_OK)
    e = nvs_commit(h);
  if (e == ESP_OK) {
    size_t check = n;
    uint8_t *verify = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!verify)
      e = ESP_ERR_NO_MEM;
    else {
      e = nvs_get_blob(h, key, verify, &check);
      if (e == ESP_OK && (check != n || memcmp(verify, bytes, n)))
        e = ESP_FAIL;
      free(verify);
    }
  }
  nvs_close(h);
  save_error = e;
  if (e == ESP_OK) {
    generation++;
    return true;
  }
  return false;
}
static void load_rules(uint8_t *bytes, sp_model_t *scratch) {
  nvs_handle_t h;
  bool valid = false, present = false;
  esp_err_t opened = nvs_open("spotting", NVS_READONLY, &h);
  if (opened != ESP_OK && opened != ESP_ERR_NVS_NOT_FOUND)
    present = true;
  if (opened == ESP_OK) {
    for (unsigned i = 0; i < 2; i++) {
      size_t n;
      size_t existing = 0;
      esp_err_t probe =
          nvs_get_blob(h, i ? "watch_b" : "watch_a", NULL, &existing);
      if (probe != ESP_ERR_NVS_NOT_FOUND)
        present = true;
      if (!read_nvs(h, i ? "watch_b" : "watch_a", bytes, &n))
        continue;
      if (bytes[4] != 1 || bytes[5] != 0) {
        readonly = true;
        snprintf(message, sizeof(message),
                 "Newer watch schema / retained, changes disabled");
        continue;
      }
      sp_config_t cfg;
      uint32_t gen;
      if (sp_rules_decode(bytes, n, &cfg, scratch, &gen) &&
          valid_config(&cfg) && (!valid || gen > generation)) {
        config = cfg;
        memcpy(model->watches, scratch->watches, sizeof(model->watches));
        model->watch_count = scratch->watch_count;
        model->next_rule = scratch->next_rule;
        generation = gen;
        valid = true;
      }
    }
    nvs_close(h);
  }
  if (valid) {
    ready = true;
    ham_alert_service_external_watches(true);
  } else if (present) {
    readonly = true;
    snprintf(
        message, sizeof(message),
        "Watch storage unreadable / retained; legacy alerts remain active");
  } else
    snprintf(message, sizeof(message),
             "Waiting for legacy watch settings before migration");
}
static void migrate(uint8_t *bytes) {
  static uint64_t retry_at;
  if (ready || readonly || ms() < retry_at)
    return;
  ham_alert_config_t legacy;
  if (!ham_alert_service_legacy_ready(&legacy))
    return;
  if (legacy.watched_call[0]) {
    sp_watch_t rule = {.bands = legacy.bands,
                       .sources = SP_PSK_SOURCE,
                       .cooldown = legacy.cooldown_seconds,
                       .enabled =
                           (legacy.rules & (1U << HAM_ALERT_WATCHED)) != 0,
                       .notify = true,
                       .sound = legacy.sound};
    sp_call(rule.call, legacy.watched_call);
    const unsigned map[] = {SP_FT8, SP_FT4,  SP_JS8, SP_WSPR,
                            SP_PSK, SP_RTTY, SP_CW,  SP_OTHER};
    for (unsigned i = 0; i < 8; i++)
      if (legacy.modes & (1U << i))
        rule.modes |= 1U << map[i];
    if (!sp_watch_valid(&rule) || !sp_watch_save(model, &rule)) {
      readonly = true;
      snprintf(message, sizeof(message),
               "Legacy watched call is invalid / retained in Ham Alerts");
      return;
    }
  }
  if (save_rules(bytes)) {
    ready = true;
    ham_alert_service_external_watches(true);
    snprintf(message, sizeof(message),
             "Watch rules saved / legacy preferences preserved");
  } else {
    model->watch_count = 0;
    retry_at = ms() + 30000;
    snprintf(message, sizeof(message),
             "Watch migration save failed / legacy alerts still active");
  }
}
static void history_load(uint8_t *bytes, sp_model_t *scratch) {
  for (unsigned i = 0; i < 2; i++) {
    const char *name =
        i ? "cache/spotting_history_b.v1" : "cache/spotting_history_a.v1";
    size_t n;
    uint32_t gen;
    if (sd_storage_blob_size(name, &n) != ESP_OK || n > SP_HISTORY_BYTES ||
        n < 16 || sd_storage_read_blob(name, bytes, n) != ESP_OK)
      continue;
    if (bytes[4] != 1 || bytes[5] != 0)
      history_readonly = true;
    if (sp_history_decode(bytes, n, scratch, &gen) &&
        (!history_available || gen > history_generation)) {
      memcpy(model->evidence, scratch->evidence, sizeof(model->evidence));
      model->evidence_count = scratch->evidence_count;
      model->evidence_head = scratch->evidence_head;
      history_generation = gen;
      history_available = true;
    }
  }
}
static void sample_psk(radio_spots_result_t *snapshot, int64_t *previous) {
  if (!radio_spots_service_copy_latest(snapshot))
    return;
  xSemaphoreTake(mutex, portMAX_DELAY);
  sources[1].state =
      !config.psk_enabled                            ? SP_UNCONFIGURED
      : snapshot->status == RADIO_SPOTS_RATE_LIMITED ? SP_RATE_LIMITED
      : snapshot->status == RADIO_SPOTS_CURRENT
          ? (snapshot->snapshot.spot_count ? SP_LIMITED : SP_EMPTY)
      : snapshot->snapshot.schema_version ? SP_STALE
                                          : SP_ERROR;
  xSemaphoreGive(mutex);
  if (!snapshot->snapshot.schema_version ||
      snapshot->snapshot.fetched_at_utc == *previous)
    return;
  bool baseline = *previous == 0;
  *previous = snapshot->snapshot.fetched_at_utc;
  for (unsigned i = 0; i < snapshot->snapshot.spot_count && i < RADIO_SPOT_MAX;
       i++) {
    const radio_spot_t *src = snapshot->snapshot.spots + i;
    sp_report_t p = {.source = SP_PSK_SOURCE,
                     .snr = src->snr,
                     .wpm = INT16_MIN,
                     .received_utc = time(NULL),
                     .event_utc = src->reported_at_utc,
                     .flags = SP_APPROX_FREQ,
                     .precision_hz = 4};
    if (!sp_call(p.call, src->sender) || !isfinite(src->frequency_mhz) ||
        src->frequency_mhz <= 0)
      continue;
    p.hz = llround((double)src->frequency_mhz * 1000000.);
    p.band = sp_band(p.hz);
    p.mode = sp_mode(src->mode);
    sp_text(p.reporter, 20, src->receiver);
    sp_text(p.raw_mode, 12, src->mode);
    sp_text(p.grid, 9, src->sender_grid);
    if (sp_grid(p.grid, &p.latitude, &p.longitude))
      p.flags |= SP_GRID;
    if (p.event_utc >= 1704067200)
      p.flags |= SP_EVENT;
    if (baseline)
      p.flags |= SP_BASELINE;
    if (snapshot->status != RADIO_SPOTS_CURRENT)
      p.flags |= SP_CACHED;
    sp_text(
        p.comment, sizeof(p.comment),
        "Regional PSK sample / selected Band Activity modes; grid is coarse");
    ingest_record(&p);
  }
}
static void worker(void *unused) {
  (void)unused;
  uint8_t *bytes =
      heap_caps_malloc(SP_HISTORY_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  sp_model_t *scratch = heap_caps_calloc(1, sizeof(*scratch),
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  radio_spots_result_t *psk =
      heap_caps_calloc(1, sizeof(*psk), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!bytes || !scratch || !psk) {
    free(bytes);
    free(scratch);
    free(psk);
    save_error = ESP_ERR_NO_MEM;
    xSemaphoreTake(mutex, portMAX_DELAY);
    snprintf(message, sizeof(message),
             "Spotting worker allocation failed / restart required");
    for (unsigned i = 0; i < 3; i++)
      sources[i].state = SP_ERROR;
    xSemaphoreGive(mutex);
    vTaskDelete(NULL);
    return;
  }
  xSemaphoreTake(mutex, portMAX_DELAY);
  load_rules(bytes, scratch);
  history_load(bytes, scratch);
  cluster_scope();
  xSemaphoreGive(mutex);
  free(scratch);
  uint64_t next_connect = ms() + 60000, last_save = 0, last_history = 0,
           next_psk = 0, next_diagnostic = 0;
  spotting_memory_guard_t memory_guard = {0};
  unsigned backoff = 1;
  int64_t previous_psk = 0;
  bool pota_baseline = true;
  unsigned processed_pota = 0, previous_pota_batch = 0;
  for (;;) {
    uint64_t now = ms();
    if (connection < 0)
      memory_guard.tracking = false;
    command_t cmd;
    unsigned handled = 0;
    while (handled++ < 16 && xQueueReceive(commands, &cmd, 0) == pdTRUE) {
      bool reconnect = false;
      xSemaphoreTake(mutex, portMAX_DELAY);
      if (readonly)
        save_error = ESP_ERR_INVALID_STATE;
      else if (cmd.kind == 1) {
        cmd.watch.armed_utc = time(NULL);
        if (!sp_watch_save(model, &cmd.watch)) {
          save_error = ESP_ERR_INVALID_ARG;
          snprintf(message, 128,
                   "Watch not saved / duplicate or 64-watch limit");
        } else {
          save_error = ESP_OK;
          dirty = true;
          history_dirty = true;
          history_revision++;
        }
      } else if (cmd.kind == 2) {
        if (!sp_watch_delete(model, cmd.id))
          save_error = ESP_ERR_NOT_FOUND;
        else {
          save_error = ESP_OK;
          dirty = true;
        }
      } else if (cmd.kind == 3) {
        reconnect = apply_source_config(&cmd.config);
      }
      saving = dirty;
      xSemaphoreGive(mutex);
      if (reconnect) {
        close_socket();
        next_connect = now + 3000;
      }
    }
    xSemaphoreTake(mutex, portMAX_DELAY);
    migrate(bytes);
    sp_config_t cfg = config;
    bool need_save =
        dirty && now - last_save >= (save_error == ESP_OK ? 500 : 30000);
    size_t n = need_save ? sp_rules_encode(bytes, SP_RULE_BYTES, &config, model,
                                           generation + 1)
                         : 0;
    xSemaphoreGive(mutex);
    if (need_save &&
        n) { // No UI lock is held during NVS; only this worker mutates rules.
      bool ok = save_rules(bytes);
      xSemaphoreTake(mutex, portMAX_DELAY);
      dirty = saving = !ok;
      snprintf(message, sizeof(message),
               ok ? "Watch rules saved"
                  : "Watch save failed / prior committed rules retained");
      xSemaphoreGive(mutex);
      last_save = now;
    }
    if (now >= next_psk) {
      sample_psk(psk, &previous_psk);
      next_psk = now + 1000;
    }
    unsigned batch = 0;
    sp_report_t *report = &worker_io->report;
    while (batch++ < 64 && xQueueReceive(ingest, report, 0) == pdTRUE) {
      if (pota_baseline)
        report->flags |= SP_BASELINE;
      ingest_record(report);
      processed_pota++;
    }
    if (processed_pota && now > 15000)
      pota_baseline = false;
    pota_status_t pota_state;
    int64_t pota_fetched = 0;
    bool pota_known = pota_service_peek(&pota_state, &pota_fetched, NULL);
    feed_timing_t psk_schedule, pota_schedule;
    bool psk_schedule_known = radio_spots_service_timing(&psk_schedule);
    bool pota_schedule_known = pota_service_timing(&pota_schedule);
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (psk_schedule_known)
      poll_timing[0] = psk_schedule;
    if (pota_schedule_known)
      poll_timing[1] = pota_schedule;
    if (pota_known && config.pota_enabled) {
      if (pota_state == POTA_CACHED)
        sources[2].state = SP_STALE;
      else if (pota_state == POTA_ERROR &&
               !(atomic_load(&pota_batch_empty) &&
                 time(NULL) - atomic_load(&pota_batch_utc) < 300))
        sources[2].state = SP_ERROR;
    }
    sources[2].dropped = atomic_load(&queue_drops);
    unsigned batch_revision = atomic_load(&pota_batch_revision);
    if (batch_revision != previous_pota_batch) {
      previous_pota_batch = batch_revision;
      sources[2].last_receipt = atomic_load(&pota_batch_utc);
      sources[2].state = atomic_load(&pota_batch_empty) ? SP_EMPTY : SP_LIMITED;
    }
    if (!config.pota_enabled)
      sources[2].state = SP_UNCONFIGURED;
    if (config.pota_enabled && sources[2].last_receipt &&
        time(NULL) - sources[2].last_receipt > 300)
      sources[2].state = SP_STALE;
    xSemaphoreGive(mutex);
    if (!cfg.cluster_enabled || !sp_call((char[20]){0}, cfg.login)) {
      close_socket();
      xSemaphoreTake(mutex, portMAX_DELAY);
      sources[0].state = SP_UNCONFIGURED;
      sources[0].problem = SP_PROBLEM_NONE;
      xSemaphoreGive(mutex);
    } else if (!atomic_load(&wifi_ready)) {
      close_socket();
      if (next_connect < now + 5000)
        next_connect = now + 5000;
      xSemaphoreTake(mutex, portMAX_DELAY);
      sources[0].state = SP_DISCONNECTED;
      sources[0].problem = SP_PROBLEM_NONE;
      xSemaphoreGive(mutex);
    } else if (connection < 0 && now >= next_connect) {
      xSemaphoreTake(mutex, portMAX_DELAY);
      sources[0].state = SP_CONNECTING;
      sources[0].problem = SP_PROBLEM_NONE;
      xSemaphoreGive(mutex);
      if (connect_socket(&cfg)) {
        backoff = 1;
        xSemaphoreTake(mutex, portMAX_DELAY);
        sources[0].state = SP_CONNECTING;
        snprintf(message, sizeof(message),
                 "Cluster socket open / awaiting login");
        xSemaphoreGive(mutex);
      } else {
        /* A busy LOCAL gate is not a provider failure. Keep bounded one-second
         * wait windows close enough that AIS sees the queued reader when it
         * yields. Exponential provider backoff otherwise misses every slot. */
        if (connect_reason <= 3) {
          next_connect = ms() + 250 + esp_random() % 500;
          backoff = 1;
        } else {
          next_connect = ms() + backoff * 1000 + esp_random() % 1000;
          backoff = backoff < 60 ? backoff * 2 : 60;
          if (backoff > 60)
            backoff = 60;
        }
        xSemaphoreTake(mutex, portMAX_DELAY);
        sources[0].state = connect_reason <= 3 ? SP_CONNECTING : SP_ERROR;
        sources[0].problem = connect_reason == 4   ? SP_PROBLEM_DNS
                             : connect_reason == 5 ? SP_PROBLEM_SOCKET
                             : connect_reason == 6 ? SP_PROBLEM_TCP
                                                   : SP_PROBLEM_NONE;
        snprintf(message, sizeof(message), "Cluster %s",
                 connect_reason == 1   ? "waiting for 64 KB memory reserve"
                 : connect_reason == 2 ? "waiting for stream admission"
                 : connect_reason == 3 ? "waiting for network admission"
                 : connect_reason == 4 ? "DNS lookup failed"
                 : connect_reason == 5 ? "socket setup failed"
                                       : "TCP connect failed");
        xSemaphoreGive(mutex);
      }
    }
    if (connection >= 0) {
      size_t internal_free =
          heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      bool was_low = memory_guard.tracking;
      bool withdraw =
          spotting_memory_withdraw(&memory_guard, internal_free, ms());
      if (was_low && !memory_guard.tracking)
        ESP_LOGI(TAG,
                 "Cluster transient reserve recovered: free=%u low_ms=%llu",
                 (unsigned)internal_free,
                 (unsigned long long)(ms() - memory_guard.low_since_ms));
      if (withdraw) {
        ESP_LOGW(TAG, "Cluster reserve withdrawal: free=%u owner=%s",
                 (unsigned)internal_free, network_gate_owner());
        close_socket();
        next_connect = now + 60000;
        xSemaphoreTake(mutex, portMAX_DELAY);
        sources[0].state = SP_DISCONNECTED;
        sources[0].problem = SP_PROBLEM_MEMORY;
        xSemaphoreGive(mutex);
      } else {
        uint8_t *input = worker_io->input;
        unsigned received = 0;
        for (unsigned i = 0; i < 2; i++) {
          int got = read_cluster(input, sizeof(worker_io->input));
          if (got == -2)
            break;
          if (got > 0) {
            received += got;
            rx_total += got;
            sp_stream_feed(&stream, input, got, line, send_bytes, NULL);
            if (stream.prompt && !logged) {
              char login[24];
              int len = snprintf(login, sizeof(login), "%s\r\n", cfg.login);
              ESP_LOGI(TAG, "Cluster login call=[%s] payload_bytes=%d",
                       cfg.login, len);
              send_bytes(NULL, (const uint8_t *)login, len);
              logged = true;
              ESP_LOGI(TAG, "Cluster login prompt handled");
            }
          } else {
            if (!got || (errno != EAGAIN && errno != EWOULDBLOCK)) {
              last_receive_error = got < 0 ? errno : 0;
              ESP_LOGW(TAG, "Cluster read closed: result=%d errno=%d", got,
                       last_receive_error);
              close_socket();
              next_connect = now + 30000;
            }
            break;
          }
        }
        xSemaphoreTake(mutex, portMAX_DELAY);
        if (received)
          sources[0].last_bytes_ms = now;
        sources[0].malformed = parser_bad + stream.malformed + stream.overlong;
        if (connection < 0) {
          sources[0].state = SP_DISCONNECTED;
          sources[0].problem = SP_PROBLEM_CLOSED;
        } else if (authenticated) {
          sources[0].state = SP_CONNECTED;
          sources[0].problem = SP_PROBLEM_NONE;
          if (!auth_reported) {
            snprintf(message, sizeof(message),
                     "Cluster authenticated / upstream scope limited");
            auth_reported = true;
          }
          cluster_scope();
        }
        xSemaphoreGive(mutex);
        if (connection >= 0 && !authenticated &&
            login_expired(ms(), session_ms)) {
          ESP_LOGW(TAG, "Cluster login not confirmed after 20 seconds");
          close_socket();
          next_connect = now + 60000;
          xSemaphoreTake(mutex, portMAX_DELAY);
          sources[0].state = SP_ERROR;
          sources[0].problem = SP_PROBLEM_LOGIN;
          snprintf(message, sizeof(message),
                   "Cluster login not confirmed / retrying");
          xSemaphoreGive(mutex);
        }
      }
    }
    if (now - last_history >= 60000) {
      xSemaphoreTake(mutex, portMAX_DELAY);
      n = history_dirty && !history_readonly
              ? sp_history_encode(bytes, SP_HISTORY_BYTES, model,
                                  history_generation + 1)
              : 0;
      uint32_t revision = history_revision;
      xSemaphoreGive(mutex);
      if (n) {
        const char *name = (history_generation + 1) & 1
                               ? "cache/spotting_history_a.v1"
                               : "cache/spotting_history_b.v1";
        esp_err_t e = sd_storage_write_blob(name, bytes, n);
        xSemaphoreTake(mutex, portMAX_DELAY);
        history_available = e == ESP_OK;
        if (e == ESP_OK) {
          history_generation++;
          if (revision == history_revision)
            history_dirty = false;
        }
        xSemaphoreGive(mutex);
      }
      last_history = now;
    }
    if (now >= next_diagnostic) {
      xSemaphoreTake(mutex, portMAX_DELAY);
      unsigned retained = model->count, watches = model->watch_count;
      uint32_t accepted = model->accepted, evicted = model->evicted;
      sp_source_state_t cluster = sources[0].state;
      bool watch_ready = ready;
      xSemaphoreGive(mutex);
      ESP_LOGI(TAG,
               "ready=%u cluster_state=%u retained=%u accepted=%lu evicted=%lu "
               "watches=%u drops=%u internal_free=%u stack_unused=%u "
               "connect_reason=%u fd=%d login=%u auth=%u rx_bytes=%lu "
               "resolver=%d connect_errno=%d",
               watch_ready, (unsigned)cluster, retained,
               (unsigned long)accepted, (unsigned long)evicted, watches,
               atomic_load(&queue_drops),
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL |
                                                 MALLOC_CAP_8BIT),
               (unsigned)uxTaskGetStackHighWaterMark(NULL), connect_reason,
               connection, logged, authenticated, (unsigned long)rx_total,
               last_resolve_error, last_connect_error);
      next_diagnostic = now + 30000;
    }
    xSemaphoreTake(mutex, portMAX_DELAY);
    cluster_timing = (feed_timing_t){
        .sampled_ms = ms(),
        .deadline_ms = next_connect,
        .action = !cfg.cluster_enabled        ? FEED_DISABLED
                  : !atomic_load(&wifi_ready) ? FEED_WAITING_WIFI
                  : connection >= 0
                      ? (authenticated ? FEED_STREAMING : FEED_CONNECTING)
                  : connect_reason == 1 ? FEED_WAITING_RESOURCES
                  : connect_reason > 1 && connect_reason <= 3
                      ? FEED_WAITING_NETWORK
                  : sources[0].state == SP_ERROR ||
                          sources[0].state == SP_DISCONNECTED
                      ? FEED_RETRY
                      : FEED_CONNECTING};
    xSemaphoreGive(mutex);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
esp_err_t spotting_service_start(void) {
  if (running)
    return ESP_OK;
  mutex = xSemaphoreCreateMutex();
  commands = xQueueCreate(16, sizeof(command_t));
  model =
      heap_caps_calloc(1, sizeof(*model), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  queries = heap_caps_calloc(1, sizeof(*queries),
                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  worker_io = heap_caps_calloc(1, sizeof(*worker_io),
                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  uint8_t *storage = heap_caps_calloc(64, sizeof(sp_report_t),
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (storage)
    ingest =
        xQueueCreateStatic(64, sizeof(sp_report_t), storage, &ingest_control);
  if (!mutex || !commands || !model || !queries || !ingest || !worker_io) {
    if (commands)
      vQueueDelete(commands);
    if (ingest)
      vQueueDelete(ingest);
    if (mutex)
      vSemaphoreDelete(mutex);
    free(worker_io);
    worker_io = NULL;
    free(model);
    free(queries);
    queries = NULL;
    free(storage);
    mutex = NULL;
    commands = ingest = NULL;
    model = NULL;
    return ESP_ERR_NO_MEM;
  }
  snprintf(sources[0].scope, 96,
           "Read-only DX cluster / server filters unknown");
  snprintf(sources[1].scope, 96,
           "PSK regional sample / up to 40, existing selected modes");
  snprintf(sources[2].scope, 96,
           "POTA public spots / bounded queue; park coordinates");
  defaults();
  sources[0].state = config.cluster_enabled ? SP_CONNECTING : SP_UNCONFIGURED;
  sources[1].state = config.psk_enabled ? SP_CONNECTING : SP_UNCONFIGURED;
  sources[2].state = config.pota_enabled ? SP_CONNECTING : SP_UNCONFIGURED;
  running = xTaskCreate(worker, "spotting", 8192, NULL, 3, NULL) == pdPASS;
  if (!running) {
    vQueueDelete(commands);
    vQueueDelete(ingest);
    vSemaphoreDelete(mutex);
    free(worker_io);
    worker_io = NULL;
    free(model);
    free(queries);
    queries = NULL;
    free(storage);
    mutex = NULL;
    commands = ingest = NULL;
    model = NULL;
  }
  return running ? ESP_OK : ESP_ERR_NO_MEM;
}
void spotting_service_pota(const char *call, const char *reporter,
                           const char *freq, const char *mode, const char *park,
                           const char *comment, const char *event,
                           uint64_t provider_id, float lat, float lon) {
  if (!ingest)
    return;
  sp_report_t p = {.source = SP_POTA,
                   .origin = SP_POTA,
                   .provider_id = provider_id,
                   .snr = INT16_MIN,
                   .wpm = INT16_MIN,
                   .received_utc = time(NULL),
                   .latitude = lat,
                   .longitude = lon,
                   .flags = 0,
                   .precision_hz = 1000};
  if (!sp_call(p.call, call) || !sp_frequency(freq, 1000, &p.hz))
    return;
  const char *decimal = strchr(freq, '.');
  if (decimal)
    for (const char *c = decimal + 1; *c && p.precision_hz > 1; c++)
      p.precision_hz /= 10;
  if (isfinite(lat) && isfinite(lon) && fabsf(lat) <= 90 && fabsf(lon) <= 180)
    p.flags |= SP_PARK;
  p.band = sp_band(p.hz);
  p.mode = sp_mode(mode);
  sp_text(p.reporter, 20, reporter);
  sp_text(p.raw_mode, 12, mode);
  sp_text(p.park, 20, park);
  sp_text(p.comment, sizeof(p.comment), comment);
  if (comment && strlen(comment) > SP_COMMENT_MAX)
    p.flags |= SP_TRUNCATED;
  p.event_utc = sp_iso_utc(event);
  if (p.event_utc)
    p.flags |= SP_EVENT;
  if (!atomic_load(&pota_batch_revision))
    p.flags |= SP_BASELINE;
  if (xQueueSend(ingest, &p, 0) != pdTRUE)
    atomic_fetch_add(&queue_drops, 1);
}
bool spotting_service_config(sp_config_t *out) {
  if (!out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  *out = config;
  xSemaphoreGive(mutex);
  return true;
}
static esp_err_t post(command_t *cmd) {
  if (!commands || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return ESP_ERR_INVALID_STATE;
  bool allowed = ready && !readonly;
  xSemaphoreGive(mutex);
  if (!allowed)
    return ESP_ERR_INVALID_STATE;
  return xQueueSend(commands, cmd, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
esp_err_t spotting_service_configure(const sp_config_t *c) {
  if (!valid_config(c))
    return ESP_ERR_INVALID_ARG;
  command_t cmd = {.kind = 3, .config = *c};
  if (!commands || !mutex ||
      xSemaphoreTake(mutex, pdMS_TO_TICKS(250)) != pdTRUE)
    return ESP_ERR_TIMEOUT;
  if (!ready || readonly) {
    xSemaphoreGive(mutex);
    return ESP_ERR_INVALID_STATE;
  }
  uint32_t previous = config.revision;
  bool queued = xQueueSend(commands, &cmd, 0) == pdTRUE;
  xSemaphoreGive(mutex);
  if (!queued)
    return ESP_ERR_TIMEOUT;
  for (unsigned i = 0; i < 500; i++) {
    vTaskDelay(pdMS_TO_TICKS(10));
    if (xSemaphoreTake(mutex, 0) != pdTRUE)
      continue;
    bool applied = config.revision != previous;
    esp_err_t error = save_error;
    bool settled = !saving || error != ESP_OK;
    xSemaphoreGive(mutex);
    if (applied && settled)
      return error;
  }
  return ESP_ERR_TIMEOUT;
}
esp_err_t spotting_service_watch(const sp_watch_t *w) {
  if (!sp_watch_valid(w))
    return ESP_ERR_INVALID_ARG;
  command_t cmd = {.kind = 1, .watch = *w};
  return post(&cmd);
}
esp_err_t spotting_service_delete(uint32_t id) {
  command_t cmd = {.kind = 2, .id = id};
  return post(&cmd);
}
bool spotting_service_watch_copy(uint32_t id, sp_watch_t *out) {
  if (!out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  bool found = false;
  for (unsigned i = 0; i < model->watch_count; i++)
    if (model->watches[i].id == id) {
      *out = model->watches[i];
      found = true;
      break;
    }
  xSemaphoreGive(mutex);
  return found;
}
static unsigned collect(const sp_filter_t *f, uint64_t *ids) {
  unsigned count = 0;
  int64_t now = time(NULL);
  uint64_t mono = ms();
  for (unsigned n = 0; n < model->count; n++) {
    unsigned i = (model->head + SP_REPORT_MAX - 1 - n) % SP_REPORT_MAX;
    if (sp_filter_match(model, model->reports + i, f, now, mono))
      ids[count++] = model->reports[i].id;
  }
  return count;
}
static const sp_report_t *find_report(uint64_t id) {
  for (unsigned n = 0; n < model->count; n++)
    if (model->reports[n].id == id)
      return model->reports + n;
  return NULL;
}
unsigned spotting_service_freeze(const sp_filter_t *f,
                                 uint64_t ids[SP_REPORT_MAX]) {
  if (!f || !ids || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return 0;
  unsigned n = collect(f, ids);
  xSemaphoreGive(mutex);
  return n;
}
bool spotting_service_view(const sp_filter_t *filter, unsigned offset,
                           bool watchlist, const uint64_t *frozen,
                           unsigned frozen_count, sp_view_t *out) {
  if (!out || !filter || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  memset(out, 0, sizeof(*out));
  out->revision = model->revision;
  out->sampled_ms = ms();
  out->accepted = model->accepted;
  out->retained = model->count;
  out->watches = model->watch_count;
  out->offset = offset;
  out->evicted = model->evicted;
  out->duplicates = model->duplicates;
  out->suppressed = model->suppressed;
  out->ready = ready;
  out->saving = saving;
  out->history_available = history_available;
  out->readonly = readonly;
  out->save_error = save_error;
  snprintf(out->message, 128, "%s", message);
  memcpy(out->sources, sources, sizeof(sources));
  out->wifi_online = atomic_load(&wifi_ready);
  out->source_enabled[0] = config.cluster_enabled;
  out->source_enabled[1] = config.psk_enabled;
  out->source_enabled[2] = config.pota_enabled;
  out->timing[0] = cluster_timing;
  out->timing[1] = poll_timing[0];
  out->timing[2] = poll_timing[1];
  /* The POTA legacy nearest-parks snapshot treats a verified empty feed as
   * NOT_FOUND. Spotting has explicit fresh-empty evidence; don't relabel it
   * a remote request failure. Other errors remain visible. */
  if (out->sources[2].state == SP_EMPTY &&
      out->timing[2].error == ESP_ERR_NOT_FOUND)
    out->timing[2].error = ESP_OK;
  for (unsigned i = 0; i < model->watch_count; i++)
    out->enabled_watches += model->watches[i].enabled;
  sp_filter_t counts = *filter;
  counts.bands = SP_ALL_BANDS;
  uint64_t *ids = queries->ids;
  unsigned n = 0;
  uint16_t *seen = queries->seen;
  unsigned unique = 0;
  for (unsigned at = 0; at < model->count; at++) {
    const sp_report_t *p = model->reports + at;
    if (!sp_filter_match(model, p, &counts, time(NULL), ms()))
      continue;
    out->band_counts[p->band]++;
    bool found = false;
    for (unsigned j = 0; j < unique; j++)
      if (!strcmp(p->call, model->reports[seen[j]].call)) {
        found = true;
        break;
      }
    if (!found)
      seen[unique++] = at;
  }
  out->stations = unique;

  if (watchlist) {
    for (unsigned i = 0; i < model->watch_count; i++) {
      char search[20];
      sp_text(search, sizeof(search), filter->search);
      for (unsigned j = 0; search[j]; j++)
        search[j] = toupper((unsigned char)search[j]);
      if (search[0] && !strstr(model->watches[i].call, search))
        continue;
      unsigned matched = out->matched++;
      if (matched < offset || out->rows >= SP_PAGE_ROWS)
        continue;
      unsigned row = out->rows++;
      out->watch_rows[row] = model->watches[i];
      out->last_valid[row] =
          sp_latest_match(model, model->watches[i].id, out->last + row);
    }
  } else {
    n = frozen ? frozen_count : collect(filter, ids);
    const uint64_t *order = frozen ? frozen : ids;
    out->matched = n;
    for (unsigned i = offset; i < n && out->rows < SP_PAGE_ROWS; i++) {
      const sp_report_t *p = find_report(order[i]);
      unsigned row = out->rows++;
      if (p) {
        out->reports[row] = *p;
        const sp_watch_t *w = sp_watch_for(model, p->call);
        out->saved[row] = w ? (w->enabled && w->notify ? 2 : 1) : 0;
      } else
        out->reports[row].id = order[i];
    }
  }
  xSemaphoreGive(mutex);
  return true;
}
bool spotting_service_report(uint64_t id, sp_report_t *out) {
  if (!out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  const sp_report_t *p = find_report(id);
  if (p)
    *out = *p;
  xSemaphoreGive(mutex);
  return p != NULL;
}
bool spotting_service_alert(uint32_t id, sp_report_t *out) {
  if (!out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  bool ok = sp_evidence_find(model, id, out);
  xSemaphoreGive(mutex);
  return ok;
}
bool spotting_service_watch_find(const char *call, bool base, sp_watch_t *out) {
  if (!call || !out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  bool found = false;
  for (unsigned i = 0; i < model->watch_count; i++)
    if (model->watches[i].base == base &&
        sp_match_call(model->watches[i].call, call, false)) {
      *out = model->watches[i];
      found = true;
      break;
    }
  xSemaphoreGive(mutex);
  return found;
}
unsigned spotting_service_map(const sp_filter_t *filter, sp_report_t *out,
                              unsigned capacity) {
  if (!filter || !out || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return 0;
  unsigned count = 0;
  for (unsigned i = 0; i < model->count && count < capacity; i++) {
    unsigned at = (model->head + SP_REPORT_MAX - 1 - i) % SP_REPORT_MAX;
    const sp_report_t *p = model->reports + at;
    if ((p->flags & (SP_STATION | SP_PARK | SP_GRID)) &&
        sp_filter_match(model, p, filter, time(NULL), ms()))
      out[count++] = *p;
  }
  xSemaphoreGive(mutex);
  return count;
}
bool spotting_service_revision(uint32_t *revision) {
  if (!revision || !mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  *revision = model->revision;
  xSemaphoreGive(mutex);
  return true;
}

void spotting_service_pota_batch(unsigned reports, bool valid_empty) {
  atomic_store(&pota_batch_count, reports);
  atomic_store(&pota_batch_empty, valid_empty);
  atomic_store(&pota_batch_utc, time(NULL));
  atomic_fetch_add(&pota_batch_revision, 1);
}

void spotting_service_wifi_ready(bool online) {
  /* Canonical GOT_IP/disconnect events, never a startup ESP-Hosted RPC. */
  atomic_store(&wifi_ready, online);
}
