#pragma once
#include "solar_service.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SH_METRICS 9
#define SH_RECORDS 4096
#define SH_VIEW_POINTS 384
#define SH_RETENTION_SECONDS (7LL * 86400)
enum { SH_TIME_UNKNOWN, SH_OBSERVATION, SH_ESTIMATE, SH_PROVIDER_ISSUE };
typedef struct {
    int64_t observed_utc, retrieved_utc;
    uint32_t interval_seconds;
    float value;
    uint8_t metric, quality, source, reserved;
    char category[12];
} sh_record_t;
typedef struct {
    uint32_t magic, version, count, revision;
    int64_t collected_since;
    sh_record_t rows[SH_RECORDS];
} sh_archive_t;
typedef struct {
    uint32_t revision;
    unsigned metric, days, count, total;
    bool loading, sd_available, clock_valid, partial, failed;
    int64_t now, collected_since, first, last;
    float latest, high, low;
    char latest_category[12], message[144];
    sh_record_t points[SH_VIEW_POINTS];
} sh_view_t;
_Static_assert(sizeof(sh_record_t) == 40 && offsetof(sh_archive_t, rows) == 24,
               "Solar history v1 layout requires an explicit migration when changed");
void sh_init(sh_archive_t *);
bool sh_archive_valid(const sh_archive_t *);
bool sh_offer(sh_archive_t *, const sh_record_t *, int64_t now);
void sh_prune(sh_archive_t *, int64_t now);
void sh_query(const sh_archive_t *, unsigned metric, unsigned days, int64_t now, sh_view_t *);
void solar_history_init(void);
void solar_history_offer(const solar_snapshot_t *);
/* Transfers a bounded PSRAM batch to the history worker. */
void solar_history_offer_observations(sh_record_t *owned, unsigned count);
void solar_history_request(unsigned metric, unsigned days);
bool solar_history_copy(sh_view_t *);
