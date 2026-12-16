#include "transport_drv.h"
#include "mempool.h"
#include "wifi_tx_backpressure.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
transport_channel_t *chan_arr[ESP_MAX_IF];
volatile uint8_t wifi_tx_throttling;
static transport_channel_t channels[ESP_MAX_IF];
static struct mempool pools[ESP_MAX_IF];
static bool fail_alloc,fail_send;
static unsigned allocations,frees,sends;
static void *pending;
static void (*release_pending)(void *);
static esp_err_t original(void *h,void *b,size_t n){(void)h;(void)b;(void)n;return 42;}
static esp_err_t rx(void *h,void *b,void *f,size_t n){(void)h;(void)b;(void)f;(void)n;return 77;}
transport_channel_t *__real_transport_drv_add_channel(void *h,esp_hosted_if_type_t iface,uint8_t secure,transport_channel_tx_fn_t *tx,transport_channel_rx_fn_t receive)
{
    channels[iface]=(transport_channel_t){.api_chan=h,.if_type=iface,.secure=secure,.tx=original,.rx=receive,.memp=&pools[iface]};chan_arr[iface]=&channels[iface];*tx=original;return &channels[iface];
}
transport_channel_t *__wrap_transport_drv_add_channel(void *,esp_hosted_if_type_t,uint8_t,transport_channel_tx_fn_t *,transport_channel_rx_fn_t);
void *mempool_alloc(struct mempool *pool,int size,int clear)
{assert(pool==&pools[0]||pool==&pools[1]);assert(size==MAX_TRANSPORT_BUFFER_SIZE&&clear);allocations++;return fail_alloc?NULL:calloc(1,(size_t)size);}
void mempool_free(struct mempool *pool,void *p){assert(pool==&pools[0]||pool==&pools[1]);frees++;free(p);}
int esp_hosted_tx(uint8_t iface,uint8_t num,uint8_t *b,uint16_t length,uint8_t zcopy,void (*release)(void *))
{
    assert(iface<ESP_SERIAL_IF&&!num&&zcopy==H_BUFF_ZEROCOPY&&length==54);assert(!pending);
    for(unsigned i=0;i<H_ESP_PAYLOAD_HEADER_OFFSET;i++)assert(b[i]==0);
    for(unsigned i=0;i<length;i++)assert(b[H_ESP_PAYLOAD_HEADER_OFFSET+i]==0xA5);
    sends++;if(fail_send){release(b);return ESP_FAIL;}pending=b;release_pending=release;return ESP_OK;
}
int main(void)
{
    uint8_t packet[54];memset(packet,0xA5,sizeof(packet));int station,ap,serial;
    transport_channel_tx_fn_t tx,atx,stx;
    transport_channel_t *c=__wrap_transport_drv_add_channel(&station,ESP_STA_IF,0,&tx,rx);assert(c->tx==tx&&c->rx==rx&&tx!=original);
    __wrap_transport_drv_add_channel(&ap,ESP_AP_IF,0,&atx,rx);__wrap_transport_drv_add_channel(&serial,ESP_SERIAL_IF,0,&stx,rx);assert(stx==original);
    fail_alloc=true;for(unsigned i=0;i<10000;i++)assert(tx(&station,packet,54)==ESP_ERR_NO_MEM);
    assert(wifi_tx_backpressure_count()==10000&&!sends&&!frees);assert(atx(&ap,packet,54)==ESP_ERR_NO_MEM);
    fail_alloc=false;wifi_tx_throttling=1;unsigned n=allocations;assert(tx(&station,packet,54)==ESP_ERR_NO_MEM&&allocations==n);wifi_tx_throttling=0;
    assert(tx(&station,NULL,0)==ESP_OK);assert(tx(&ap,packet,54)==ESP_ERR_INVALID_ARG);assert(tx(&station,packet,4096)==ESP_ERR_INVALID_SIZE);
    assert(tx(&station,packet,54)==ESP_OK&&pending);for(unsigned i=0;i<54;i++)assert(packet[i]==0xA5);release_pending(pending);pending=NULL;
    fail_send=true;assert(tx(&station,packet,54)==ESP_FAIL);assert(atx(&ap,packet,54)==ESP_FAIL);assert(frees==3&&sends==3);
    assert(wifi_tx_backpressure_count()==10001);puts("Wi-Fi TX PASS: actual adapter, 10000 allocation failures without assert, backpressure, caller ownership, deferred success, rejected-send cleanup, AP and unchanged RX/serial");
}
