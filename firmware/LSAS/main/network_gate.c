#include "network_gate.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static SemaphoreHandle_t transport_gate;
static const char *transport_owner = "IDLE";
static uint32_t completed_sessions;
static uint32_t waiting_tasks;
static int64_t last_release_us;

esp_err_t network_gate_init(void)
{
    if (transport_gate) return ESP_OK;
    transport_gate = xSemaphoreCreateMutex();
    return transport_gate ? ESP_OK : ESP_ERR_NO_MEM;
}

bool network_gate_acquire(TickType_t timeout)
{
    return network_gate_acquire_named("NETWORK", timeout);
}

bool network_gate_acquire_named(const char *owner, TickType_t timeout)
{
    if (!transport_gate) return false;
    __atomic_add_fetch(&waiting_tasks, 1, __ATOMIC_RELAXED);
    BaseType_t taken = xSemaphoreTake(transport_gate, timeout);
    __atomic_sub_fetch(&waiting_tasks, 1, __ATOMIC_RELAXED);
    if (taken != pdTRUE) return false;
    /* ESP-Hosted returns socket and SDIO buffers asynchronously after an HTTP
     * client is cleaned up.  Back-to-back TLS setup in the very next tick can
     * observe those buffers as unavailable and cascade every queued feed into
     * ESP_ERR_NO_MEM. Keep the mutex while enforcing a short recovery gap. */
    int64_t since_release_us = esp_timer_get_time() - last_release_us;
    if (last_release_us && since_release_us < 1000000)
        vTaskDelay(pdMS_TO_TICKS((1000000 - since_release_us + 999) / 1000));
    __atomic_store_n(&transport_owner, owner ? owner : "NETWORK", __ATOMIC_RELAXED);
    return true;
}

void network_gate_release(void)
{
    if (transport_gate) {
        __atomic_store_n(&transport_owner, "IDLE", __ATOMIC_RELAXED);
        completed_sessions++;
        last_release_us = esp_timer_get_time();
        xSemaphoreGive(transport_gate);
    }
}

const char *network_gate_owner(void)
{
    return __atomic_load_n(&transport_owner, __ATOMIC_RELAXED);
}
uint32_t network_gate_completed(void) { return completed_sessions; }
uint32_t network_gate_waiting(void)
{
    return __atomic_load_n(&waiting_tasks, __ATOMIC_RELAXED);
}
static unsigned background_streams;
bool network_gate_stream_claim(void){unsigned expected=0;return __atomic_compare_exchange_n(&background_streams,&expected,1,false,__ATOMIC_RELAXED,__ATOMIC_RELAXED);}
void network_gate_stream_release(void){__atomic_store_n(&background_streams,0,__ATOMIC_RELAXED);}
unsigned network_gate_stream_count(void){return __atomic_load_n(&background_streams,__ATOMIC_RELAXED);}
