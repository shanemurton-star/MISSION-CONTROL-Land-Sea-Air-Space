#pragma once
#include "aprs_types.h"
#include "ham_contact.h"
#include "pota_service.h"
#include "radio_spots_service.h"
#include "solar_service.h"
#include <stdbool.h>
#include <stdint.h>
#define HAM_ALERT_MAX 16
#define HAM_ALERT_LEDGER_MAX 256
#define HAM_ALERT_FENCES APRS_FAVORITES_MAX
typedef enum {
  HAM_ALERT_GRID,
  HAM_ALERT_WATCHED,
  HAM_ALERT_POTA,
  HAM_ALERT_SOLAR,
  HAM_ALERT_ARRIVAL,
  HAM_ALERT_DEPARTURE,
  HAM_ALERT_KIND_COUNT
} ham_alert_kind_t;
typedef struct {
  uint32_t rules;
  uint16_t bands;
  uint8_t modes;
  char watched_call[20];
  uint16_t radius_km, dwell_seconds, cooldown_seconds;
  bool quiet_hours, sound;
  uint8_t quiet_start, quiet_end;
} ham_alert_config_t;
typedef struct {
  uint32_t id;
  ham_alert_kind_t kind;
  int64_t observed_at, created_at;
  char identity[20], context[64], band[8], mode[12];
  bool read, dismissed;
} ham_alert_t;
typedef struct {
  char identity[20];
  bool initialized, inside, candidate;
  int64_t candidate_at, last_position;
} ham_alert_fence_t;
typedef struct {
  ham_alert_config_t config;
  unsigned count;
  uint32_t revision;
  ham_alert_t entries[HAM_ALERT_MAX];
  ham_alert_fence_t fences[HAM_ALERT_FENCES];
  struct {
    uint32_t key;
    int64_t created_at, observed_at, expires_at;
  } ledger[HAM_ALERT_LEDGER_MAX];
  uint32_t suppressed;
  bool solar_initialized;
  uint8_t solar_categories[3];
} ham_alert_state_t;
void ham_alert_defaults(ham_alert_config_t *c);
bool ham_alert_config_valid(const ham_alert_config_t *c);
void ham_alert_expire(ham_alert_state_t *s, int64_t now);
void ham_alert_evaluate(ham_alert_state_t *s, const radio_spots_result_t *spots,
                        const logbook_stats_t *stats, const pota_result_t *pota,
                        const solar_result_t *solar, int64_t now);
void ham_alert_aprs(ham_alert_state_t *s, const aprs_observation_t *o,
                    double distance_km, int64_t now);
unsigned ham_alert_unread(const ham_alert_state_t *s);
bool ham_alert_quiet(const ham_alert_config_t *c, unsigned local_hour);
/* Normalized Spotting already applied per-watch monotonic cooldown and filters.
 * Shared inbox keeps the immutable summary and dismissed-duplicate ledger. */
bool ham_alert_offer_spot(ham_alert_state_t *,uint32_t id,const char *call,
 const char *context,const char *band,const char *mode,int64_t event,int64_t now);
void ham_alert_pota_event(ham_alert_state_t *,const char *call,const char *park,
 const char *band,const char *mode,int64_t event,int64_t now);
