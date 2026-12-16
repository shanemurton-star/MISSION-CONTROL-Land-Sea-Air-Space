#pragma once
#include <stdint.h>
/* A copied observation of the owner of an operation. Deadlines are monotonic
 * milliseconds, never inferred from cache/report timestamps. */
typedef enum {
  FEED_UNSCHEDULED,
  FEED_REFRESH,
  FEED_RETRY,
  FEED_WAITING_NETWORK,
  FEED_REFRESHING,
  FEED_STREAMING,
  FEED_CONNECTING,
  FEED_WAITING_WIFI,
  FEED_WAITING_RESOURCES,
  FEED_DISABLED
} feed_action_t;
typedef struct {
  feed_action_t action;
  uint64_t deadline_ms, sampled_ms;
  int32_t error;
} feed_timing_t;
