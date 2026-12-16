#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/* ESP-IDF 6.1 consumes the L2 buffer on both success and rejection. This
 * compatibility boundary acknowledges ownership to ESP-Hosted, not delivery
 * success. It must be re-audited when either dependency changes. */
esp_err_t __wrap_esp_wifi_remote_channel_rx(void *channel, void *buffer,
                                          void *buffer_to_free, size_t length);
uint32_t wifi_rx_ownership_rejections(void);
