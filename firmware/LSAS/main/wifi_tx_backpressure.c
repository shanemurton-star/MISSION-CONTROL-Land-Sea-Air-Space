/* ESP-Hosted compatibility boundary for the installed ESP-IDF 6.1 build.
 * The upstream STA/AP callbacks assert on mempool allocation failure. Keep
 * their buffer layout, throttling and ownership, but report OOM to lwIP.
 * Compile in the Hosted target to use its exact private types/configuration;
 * no managed dependency source is patched. Re-audit on dependency changes. */
#include "transport_drv.h"
#include "mempool.h"
#include "wifi_tx_backpressure.h"
#include <string.h>
#include <errno.h>
#ifdef ESP_PLATFORM
#include "esp_idf_version.h"
#if ESP_IDF_VERSION_MAJOR != 6 || ESP_IDF_VERSION_MINOR != 1
#error "Re-audit Wi-Fi TX compatibility for this ESP-IDF version"
#endif
#endif

extern transport_channel_t *chan_arr[ESP_MAX_IF];
static uint32_t no_memory_packets;
uint32_t wifi_tx_backpressure_count(void)
{return __atomic_load_n(&no_memory_packets,__ATOMIC_RELAXED);}
static void free_sta(void *p){mempool_free(chan_arr[ESP_STA_IF]->memp,p);}
static void free_ap(void *p){mempool_free(chan_arr[ESP_AP_IF]->memp,p);}
static esp_err_t tx(void *h,void *buffer,size_t length,unsigned iface)
{
    if(!buffer||!length)return ESP_OK;
    transport_channel_t *channel=chan_arr[iface];
    if(!channel||h!=channel->api_chan)return ESP_ERR_INVALID_ARG;
    if(length>MAX_TRANSPORT_BUFFER_SIZE-H_ESP_PAYLOAD_HEADER_OFFSET)return ESP_ERR_INVALID_SIZE;
    if(iface==ESP_STA_IF&&wifi_tx_throttling){errno=-ENOBUFS;return ESP_ERR_NO_MEM;}
    uint8_t *copy=mempool_alloc(channel->memp,MAX_TRANSPORT_BUFFER_SIZE,true);
    if(!copy) {
        __atomic_add_fetch(&no_memory_packets,1,__ATOMIC_RELAXED);
        return ESP_ERR_NO_MEM; /* Caller retains its original packet. */
    }
    memcpy(copy+H_ESP_PAYLOAD_HEADER_OFFSET,buffer,length);
    /* esp_hosted_tx consumes the copied buffer on both enqueue and rejection. */
    return esp_hosted_tx(iface,0,copy,length,H_BUFF_ZEROCOPY,iface==ESP_STA_IF?free_sta:free_ap);
}
static esp_err_t sta(void *h,void *buffer,size_t length){return tx(h,buffer,length,ESP_STA_IF);}
static esp_err_t ap(void *h,void *buffer,size_t length){return tx(h,buffer,length,ESP_AP_IF);}
transport_channel_t *__real_transport_drv_add_channel(void *api_chan,esp_hosted_if_type_t if_type,
    uint8_t secure,transport_channel_tx_fn_t *tx_cb,const transport_channel_rx_fn_t rx);
transport_channel_t *__wrap_transport_drv_add_channel(void *api_chan,esp_hosted_if_type_t if_type,
    uint8_t secure,transport_channel_tx_fn_t *tx_cb,const transport_channel_rx_fn_t rx)
{
    transport_channel_t *channel=__real_transport_drv_add_channel(api_chan,if_type,secure,tx_cb,rx);
    if(channel&&tx_cb&&(if_type==ESP_STA_IF||if_type==ESP_AP_IF)) {
        *tx_cb=if_type==ESP_STA_IF?sta:ap;channel->tx=*tx_cb;
    }
    return channel;
}
