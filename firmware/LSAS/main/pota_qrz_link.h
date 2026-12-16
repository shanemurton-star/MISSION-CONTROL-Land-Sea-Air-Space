#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
typedef struct {
  bool busy;
  uint32_t revision;
  int64_t checked_at;
  esp_err_t error;
  char message[144];
} pota_qrz_link_state_t;
esp_err_t pota_qrz_link_init(void);
bool pota_qrz_link_needs_backfill(const char *station);
/* Called by QRZ worker after ordinary logbook import; no extra network
 * requests. */
esp_err_t pota_qrz_link_sync(const char *station, bool full, bool records);
bool pota_qrz_link_copy(pota_qrz_link_state_t *out);

/* Caller owns the SD lease; preserve the raw QRZ batch until indexed. */
esp_err_t pota_qrz_link_prepare_locked(const char *root, const char *station,
                                       bool full);
esp_err_t pota_qrz_link_retry_pending(void);
