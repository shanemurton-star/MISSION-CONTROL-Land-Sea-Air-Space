#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
  bool configured, connected, needs_code, dx_known, busy;
  char username[96], station[20], message[160];
  unsigned hunter_dx, activator_dx, revision;
  int64_t updated_at, next_sync;
} pota_account_state_t;
void pota_account_init(void);
bool pota_account_copy(pota_account_state_t *out);
esp_err_t pota_account_connect(const char *username, const char *password,
                               const char *station);
esp_err_t pota_account_code(const char *code, const char *station);
esp_err_t pota_account_sync(const char *station);
esp_err_t pota_account_disconnect(void);
/* Nonblocking admission only; the existing warmup scheduler calls this. */
void pota_account_schedule(const char *station);
/* Credential-free, read-only check of the provider's published OIDC metadata.
 */
esp_err_t pota_account_network_check(void);
#ifdef MC_POTA_CONNECTION_PROBE
void pota_account_start_network_probe(void);
#endif

/* Worker-only authenticated official grouped park summary; caller owns JSON. */
struct cJSON;
esp_err_t pota_account_park_stats(const char *station, bool activator,
                                  struct cJSON **out);
