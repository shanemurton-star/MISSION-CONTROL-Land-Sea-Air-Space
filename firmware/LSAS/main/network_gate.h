#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif
esp_err_t network_gate_init(void);
bool network_gate_acquire(TickType_t timeout);
/* owner must have static lifetime; diagnostics retain the label without copying. */
bool network_gate_acquire_named(const char *owner, TickType_t timeout);
void network_gate_release(void);
const char *network_gate_owner(void);
uint32_t network_gate_completed(void);
uint32_t network_gate_waiting(void);
#ifdef __cplusplus
}
#endif
/* One additional low-bandwidth read-only stream may stay connected after its
 * bounded handshake releases the ordinary gate. Normal HTTP is never excluded
 * by the lifetime of this lease. Caller enforces internal-memory reserves. */
bool network_gate_stream_claim(void);
void network_gate_stream_release(void);
unsigned network_gate_stream_count(void);
