#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(x) ((void)(x))
#define taskEXIT_CRITICAL(x) ((void)(x))
#define pdMS_TO_TICKS(x) (x)
#define pdPASS 1
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_DMA 2
#define MALLOC_CAP_SPIRAM 4
#define MALLOC_CAP_8BIT 8
size_t heap_caps_get_free_size(unsigned flags);
size_t heap_caps_get_largest_free_block(unsigned flags);
unsigned uxTaskGetStackHighWaterMark(void *task);
void *heap_caps_calloc(size_t count,size_t size,unsigned flags);
void *heap_caps_malloc(size_t size,unsigned flags);
void heap_caps_free(void *data);
int64_t esp_timer_get_time(void);
void vTaskDelay(unsigned ticks);
void vTaskDeleteWithCaps(void *task);
int xTaskCreateWithCaps(void (*function)(void *),const char *name,unsigned stack,
    void *argument,unsigned priority,void *handle,unsigned flags);
