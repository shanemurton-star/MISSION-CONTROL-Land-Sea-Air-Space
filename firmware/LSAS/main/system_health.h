#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#define HEALTH_SOURCES 11
#define HEALTH_SAMPLES 60
#include "resource_health.h"
typedef struct {
  char name[24], state[32], detail[320], age[48];
  bool warning;
} health_source_t;
typedef struct {
  health_resource_t resource[3];
  uint64_t uptime_s;
  uint32_t largest, min_internal, max_delay, waiters, completed;
  int sd_error;
  bool wifi;
  int rssi;
  char owner[32], firmware[64], utc[24];
  uint32_t trend[HEALTH_SAMPLES];
  unsigned samples;
  health_source_t source[HEALTH_SOURCES];
  char warning[128];
} system_health_snapshot_t;
typedef struct {
  lv_obj_t *arc[3], *percent[3], *capacity[3], *total[3], *network,
      *network_state, *network_rssi, *utc, *uptime, *runtime, *largest, *delay,
      *trend_scale, *footer, *spark, *source[HEALTH_SOURCES];
  system_health_snapshot_t snapshot;
} system_health_panel_t;
void system_health_create(system_health_panel_t *, lv_event_cb_t menu,
                          lv_event_cb_t wifi);
void system_health_update(system_health_panel_t *,
                          const system_health_snapshot_t *);
/* Starts a bounded background collector, no requests or changes to service
 * scheduling. */
bool system_health_collect_start(void);
bool system_health_copy(system_health_snapshot_t *);
