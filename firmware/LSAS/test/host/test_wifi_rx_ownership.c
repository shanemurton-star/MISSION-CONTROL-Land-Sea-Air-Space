#include "wifi_rx_ownership.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static esp_err_t callback_result;
static bool defer_release;
static void *pending;
static unsigned frees, calls;

static void release(void *buffer)
{
    ++frees;
    free(buffer);
}

esp_err_t __real_esp_wifi_remote_channel_rx(void *channel, void *buffer,
                                          void *buffer_to_free, size_t length)
{
    assert(channel == &calls && buffer == buffer_to_free && length == 64);
    assert(((unsigned char *)buffer)[0] == 0xA5);
    ++calls;
    if (defer_release) pending = buffer_to_free;
    else release(buffer_to_free);
    return callback_result;
}

static void receive(esp_err_t result, bool deferred)
{
    void *buffer = malloc(64);
    assert(buffer);
    memset(buffer, 0xA5, 64);
    callback_result = result;
    defer_release = deferred;
    /* Mirror the installed SDIO driver's fallback: this would double-free
     * on a synchronous rejection without ownership acknowledgement. */
    if (__wrap_esp_wifi_remote_channel_rx(&calls, buffer, buffer, 64) != ESP_OK)
        release(buffer);
}

int main(void)
{
    assert(wifi_rx_ownership_rejections() == 0);
    receive(ESP_OK, false);
    assert(calls == 1 && frees == 1 && wifi_rx_ownership_rejections() == 0);
    /* Missing callback, interface down, pbuf OOM and tcpip input rejection
     * all consume the incoming L2 buffer before returning an error. */
    const esp_err_t errors[] = {-1, -1, ESP_ERR_NO_MEM, -1};
    for (size_t i = 0; i < sizeof(errors) / sizeof(errors[0]); ++i) {
        receive(errors[i], false);
        assert(frees == calls && wifi_rx_ownership_rejections() == i + 1);
    }
    receive(ESP_OK, true);
    assert(calls == 6 && frees == 5 && pending);
    assert(((unsigned char *)pending)[0] == 0xA5);
    release(pending); pending = NULL;
    assert(frees == calls && wifi_rx_ownership_rejections() == 4);
    puts("Wi-Fi RX ownership tests passed: consumed errors, sync and deferred success.");
}
