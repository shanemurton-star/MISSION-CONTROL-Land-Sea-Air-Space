#include "json_memory.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include <stdbool.h>

static void *json_allocate(size_t size)
{
    /* Nodes and strings need no DMA/internal RAM. Do not spill a large
     * document into the transport reserve if PSRAM is unavailable. */
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void json_memory_init(void)
{
    static bool initialized;
    if (initialized) return;
    cJSON_Hooks hooks = {.malloc_fn = json_allocate, .free_fn = heap_caps_free};
    cJSON_InitHooks(&hooks);
    initialized = true;
}
