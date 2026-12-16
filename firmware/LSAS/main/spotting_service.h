#pragma once
#include "esp_err.h"
#include "feed_timing.h"
#include "spotting_model.h"
typedef enum {
  SP_UNCONFIGURED,
  SP_CONNECTING,
  SP_CONNECTED,
  SP_LIMITED,
  SP_STALE,
  SP_DISCONNECTED,
  SP_ERROR,
  SP_RATE_LIMITED,
  SP_EMPTY
} sp_source_state_t;
/* RAM-only diagnostic cause; not a persisted rule or provider identity. */
typedef enum {
  SP_PROBLEM_NONE,
  SP_PROBLEM_DNS,
  SP_PROBLEM_TCP,
  SP_PROBLEM_LOGIN,
  SP_PROBLEM_CLOSED,
  SP_PROBLEM_SOCKET,
  SP_PROBLEM_MEMORY
} sp_source_problem_t;
typedef struct {
  sp_source_state_t state;
  sp_source_problem_t problem;
  uint32_t reports, malformed, dropped;
  int64_t last_event, last_receipt;
  uint64_t last_bytes_ms;
  char scope[96];
} sp_source_status_t;
typedef struct {
  uint32_t revision, accepted, evicted, duplicates, suppressed;
  uint64_t sampled_ms;
  unsigned retained, matched, stations, watches, enabled_watches, offset;
  unsigned band_counts[16];
  unsigned rows;
  sp_report_t reports[SP_PAGE_ROWS];
  uint8_t saved[SP_PAGE_ROWS];
  sp_watch_t watch_rows[SP_PAGE_ROWS];
  bool last_valid[SP_PAGE_ROWS];
  sp_report_t last[SP_PAGE_ROWS];
  sp_source_status_t sources[3];
  bool ready, saving, history_available, readonly;
  bool wifi_online, source_enabled[3];
  feed_timing_t timing[3];
  esp_err_t save_error;
  char message[128];
} sp_view_t;
esp_err_t spotting_service_start(void);
bool spotting_service_config(sp_config_t *);
esp_err_t spotting_service_configure(const sp_config_t *);
esp_err_t spotting_service_watch(const sp_watch_t *);
esp_err_t spotting_service_delete(uint32_t id);
bool spotting_service_watch_copy(uint32_t id, sp_watch_t *);
bool spotting_service_view(const sp_filter_t *, unsigned offset, bool watchlist,
                           const uint64_t *frozen, unsigned frozen_count,
                           sp_view_t *);
unsigned spotting_service_freeze(const sp_filter_t *,
                                 uint64_t ids[SP_REPORT_MAX]);
bool spotting_service_report(uint64_t id, sp_report_t *);
bool spotting_service_alert(uint32_t id, sp_report_t *);
const char *spotting_source_name(unsigned source);
/* POTA adapter receives the original provider event before nearest-32 eviction.
 * Task context only, nonblocking bounded queue; unknown event time is not now.
 */
void spotting_service_pota(const char *call, const char *reporter,
                           const char *freq, const char *mode, const char *park,
                           const char *comment, const char *event,
                           uint64_t provider_id, float latitude,
                           float longitude);
bool spotting_service_watch_find(const char *call, bool base, sp_watch_t *out);
unsigned spotting_service_map(const sp_filter_t *, sp_report_t *out,
                              unsigned capacity);
bool spotting_service_revision(uint32_t *revision);

/* Successful feed parse, including a verified empty JSON array. */
void spotting_service_pota_batch(unsigned reports, bool valid_empty);

/* Called by the existing app Wi-Fi event handler. False until GOT_IP. */
void spotting_service_wifi_ready(bool online);
