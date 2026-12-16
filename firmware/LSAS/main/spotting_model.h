#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SP_REPORT_MAX 512
#define SP_WATCH_MAX 64
#define SP_EVIDENCE_MAX 100
#define SP_LEDGER_MAX 256
#define SP_COMMENT_MAX 160
#define SP_PAGE_ROWS 6
#define SP_BAND_COUNT 16
#define SP_ALL_BANDS 0xffffU
#define SP_ALL_MODES 0x1fffU
#define SP_ALL_SOURCES 7U
typedef enum {
  SP_UNKNOWN,
  SP_CW,
  SP_SSB,
  SP_FT8,
  SP_FT4,
  SP_RTTY,
  SP_WSPR,
  SP_JS8,
  SP_PSK,
  SP_FM,
  SP_AM,
  SP_DATA,
  SP_OTHER,
  SP_MODE_COUNT
} sp_mode_t;
enum { SP_CLUSTER = 1, SP_PSK_SOURCE = 2, SP_POTA = 4 };
enum {
  SP_EVENT = 1,
  SP_MINUTE = 2,
  SP_BASELINE = 4,
  SP_CACHED = 8,
  SP_STATION = 16,
  SP_REPORTER = 32,
  SP_PARK = 64,
  SP_GRID = 128,
  SP_TRUNCATED = 256,
  SP_FUTURE = 512,
  SP_APPROX_FREQ = 1024
};
typedef struct {
  uint64_t id, hz, received_ms, provider_id;
  uint32_t precision_hz;
  int64_t event_utc, received_utc;
  uint32_t session, sequence;
  uint16_t flags;
  uint8_t source, origin, mode, band;
  int16_t snr, wpm;
  float latitude, longitude, reporter_latitude, reporter_longitude;
  char call[20], reporter[20], raw_mode[12], grid[9], park[20],
      comment[SP_COMMENT_MAX + 1];
} sp_report_t;
typedef struct {
  uint32_t id, revision, bands;
  uint16_t modes, cooldown;
  uint8_t sources;
  bool enabled, notify, base, sound;
  int64_t armed_utc;
  char call[20];
} sp_watch_t;
typedef struct {
  uint32_t rule, alert;
  sp_report_t report;
} sp_evidence_t;
typedef struct {
  bool cluster_enabled, psk_enabled, pota_enabled;
  uint16_t port;
  char host[96], login[20];
  uint32_t revision;
} sp_config_t;
typedef struct {
  uint64_t key, last_ms;
  int64_t event;
  uint32_t revision;
} sp_ledger_t;
typedef struct {
  sp_report_t reports[SP_REPORT_MAX];
  sp_watch_t watches[SP_WATCH_MAX];
  sp_evidence_t evidence[SP_EVIDENCE_MAX];
  sp_ledger_t ledger[SP_LEDGER_MAX];
  unsigned count, head, watch_count, evidence_count, evidence_head;
  uint32_t revision, next_rule, accepted, duplicates, evicted, suppressed;
  int64_t clock_utc;
  uint64_t clock_ms, clock_guard_until;
} sp_model_t;
typedef struct {
  char search[20];
  uint32_t bands;
  uint16_t modes;
  uint8_t sources;
  unsigned age_minutes;
  bool watched;
} sp_filter_t;
void sp_filter_default(sp_filter_t *f);
bool sp_call(char out[20], const char *in);
bool sp_base(char out[20], const char *in);
bool sp_match_call(const char *rule, const char *call, bool base);
bool sp_frequency(const char *decimal, unsigned unit, uint64_t *hz);
unsigned sp_band(uint64_t hz);
const char *sp_band_name(unsigned band);
const char *sp_mode_name(unsigned mode);
sp_mode_t sp_mode(const char *text);
void sp_text(char *out, size_t n, const char *text);
int64_t sp_hhmm(const char *text, int64_t receipt);
uint64_t sp_identity(const sp_report_t *p);
bool sp_report_valid(const sp_report_t *p);
bool sp_filter_match(const sp_model_t *s, const sp_report_t *p,
                     const sp_filter_t *f, int64_t now, uint64_t mono);
bool sp_watch_valid(const sp_watch_t *w);
/* Returns stable id, 0 on invalid/full/duplicate call+match-mode. */
uint32_t sp_watch_save(sp_model_t *s, const sp_watch_t *rule);
bool sp_watch_delete(sp_model_t *s, uint32_t id);
const sp_watch_t *sp_watch_for(const sp_model_t *s, const char *call);
bool sp_watch_matches(const sp_watch_t *w, const sp_report_t *p);
/* Ingest is independent from display filters; notification offers happen BEFORE
 * ring eviction. Caller routes qualifying evidence through shared Ham Alerts.
 */
typedef bool (*sp_alert_fn)(void *ctx, const sp_watch_t *w,
                            const sp_report_t *p, uint32_t key);
bool sp_ingest(sp_model_t *s, sp_report_t *p, int64_t now, uint64_t mono,
               sp_alert_fn alert, void *ctx);
void sp_evidence_add(sp_model_t *s, uint32_t rule, uint32_t alert,
                     const sp_report_t *p);
bool sp_evidence_find(const sp_model_t *s, uint32_t alert, sp_report_t *p);
bool sp_latest_match(const sp_model_t *s, uint32_t rule, sp_report_t *p);
bool sp_grid(const char *grid, float *lat, float *lon);

int64_t sp_iso_utc(const char *text);
