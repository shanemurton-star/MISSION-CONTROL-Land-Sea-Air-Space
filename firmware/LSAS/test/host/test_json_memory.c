#include "json_memory.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned live_allocations;
static int allocation_budget = -1;

void *heap_caps_malloc(size_t size, unsigned caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (allocation_budget == 0) return NULL;
    if (allocation_budget > 0) --allocation_budget;
    void *memory = malloc(size);
    if (memory) ++live_allocations;
    return memory;
}

void heap_caps_free(void *pointer)
{
    if (!pointer) return;
    assert(live_allocations);
    --live_allocations;
    free(pointer);
}

int main(void)
{
    json_memory_init();
    json_memory_init(); /* Idempotent; never restores the internal allocator. */
    const char *text = "{\"station\":\"KF8EFV\",\"values\":[1,2.5,true,null],\"nested\":{\"unit\":\"F\"}}";
    cJSON *document = cJSON_Parse(text);
    assert(document && live_allocations > 0);
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(document, "station")->valuestring, "KF8EFV"));
    assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(document, "values")) == 4);
    cJSON *copy = cJSON_Duplicate(document, true);
    assert(copy && cJSON_Compare(document, copy, true));
    char *printed = cJSON_PrintUnformatted(copy);
    assert(printed);
    cJSON *round_trip = cJSON_Parse(printed);
    assert(round_trip && cJSON_Compare(document, round_trip, true));
    cJSON_Delete(round_trip); cJSON_free(printed); cJSON_Delete(copy); cJSON_Delete(document);
    assert(live_allocations == 0);

    document = cJSON_Parse(text);
    unsigned retained = live_allocations;
    allocation_budget = 0;
    assert(!cJSON_PrintUnformatted(document));
    assert(!cJSON_Duplicate(document, true));
    assert(live_allocations == retained);
    allocation_budget = -1;
    cJSON_Delete(document);
    assert(live_allocations == 0);

    /* Exercise larger trees and custom-hook print-buffer growth. */
    document = cJSON_CreateArray();
    for (unsigned i = 0; i < 4096; ++i) assert(cJSON_AddItemToArray(document, cJSON_CreateNumber(i)));
    printed = cJSON_PrintUnformatted(document);
    assert(printed && strlen(printed) > 10000);
    round_trip = cJSON_Parse(printed);
    assert(round_trip && cJSON_GetArraySize(round_trip) == 4096);
    cJSON_Delete(round_trip); cJSON_free(printed); cJSON_Delete(document);
    assert(live_allocations == 0);

    /* An unavailable PSRAM allocator fails rather than silently using internal
     * RAM, and cJSON releases every partially built tree. */
    for (int budget = 0; budget < 10; ++budget) {
        allocation_budget = budget;
        document = cJSON_Parse(text);
        assert(!document);
        assert(live_allocations == 0);
    }
    allocation_budget = -1;
    assert(!cJSON_Parse("{\"bad\":[1,2,"));
    assert(live_allocations == 0);
    puts("JSON memory tests passed: PSRAM-only caps, parse/duplicate/print, large tree, exhaustion cleanup.");
    return 0;
}
