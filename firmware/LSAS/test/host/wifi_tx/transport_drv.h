#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_FAIL -1
#define MAX_TRANSPORT_BUFFER_SIZE 4096
#define H_ESP_PAYLOAD_HEADER_OFFSET 12
#define H_BUFF_ZEROCOPY 1
typedef enum {ESP_STA_IF,ESP_AP_IF,ESP_SERIAL_IF,ESP_MAX_IF} esp_hosted_if_type_t;
typedef esp_err_t (*transport_channel_tx_fn_t)(void *,void *,size_t);
typedef esp_err_t (*transport_channel_rx_fn_t)(void *,void *,void *,size_t);
typedef struct {void *api_chan;esp_hosted_if_type_t if_type;uint8_t secure;transport_channel_tx_fn_t tx;transport_channel_rx_fn_t rx;void *memp;} transport_channel_t;
extern volatile uint8_t wifi_tx_throttling;
int esp_hosted_tx(uint8_t,uint8_t,uint8_t *,uint16_t,uint8_t,void (*)(void *));
