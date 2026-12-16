#include "wifi_rx_ownership.h"

#ifdef ESP_PLATFORM
#include "esp_idf_version.h"
#if ESP_IDF_VERSION_MAJOR != 6 || ESP_IDF_VERSION_MINOR != 1
#error "Re-audit Wi-Fi RX ownership compatibility for this ESP-IDF version"
#endif
#endif

static uint32_t rejected_packets;

esp_err_t __real_esp_wifi_remote_channel_rx(void *channel, void *buffer,
                                          void *buffer_to_free, size_t length);

esp_err_t __wrap_esp_wifi_remote_channel_rx(void *channel, void *buffer,
                                          void *buffer_to_free, size_t length)
{
    esp_err_t result = __real_esp_wifi_remote_channel_rx(channel, buffer,
                                                       buffer_to_free, length);
    /* remote_net frees when no callback exists. wlanif_input frees on netif
     * down, pbuf allocation failure and input rejection, or transfers ownership
     * to the pbuf on success. ESP-Hosted's SDIO caller frees a SECOND time on
     * nonzero return. The callback has consumed ownership on every outcome;
     * suppress only that transport-side fallback free. Never touch the buffer
     * after handing it off (it may already have been freed by another task).
     * No allocation, logging or blocking is permitted in this RX path. */
    if (result != ESP_OK)
        __atomic_add_fetch(&rejected_packets, 1, __ATOMIC_RELAXED);
    return ESP_OK;
}

uint32_t wifi_rx_ownership_rejections(void)
{
    return __atomic_load_n(&rejected_packets, __ATOMIC_RELAXED);
}
