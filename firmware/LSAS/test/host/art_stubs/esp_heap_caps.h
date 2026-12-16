#pragma once
#include <stdlib.h>
#include <assert.h>
#define MALLOC_CAP_SPIRAM 1U
#define MALLOC_CAP_8BIT 2U
#define MALLOC_CAP_INTERNAL 4U
#define MALLOC_CAP_DMA 8U
extern size_t art_test_dma_free;
extern unsigned art_test_pixel_failures;
static inline void *heap_caps_malloc(size_t n, unsigned caps) {
  if(caps & MALLOC_CAP_DMA) assert(n <= 2048);
  if (art_test_pixel_failures) { art_test_pixel_failures--; return NULL; }
  return malloc(n);
}
static inline size_t heap_caps_get_free_size(unsigned caps) {
  return caps & MALLOC_CAP_INTERNAL ? art_test_dma_free : 32U*1024U*1024U;
}
static inline size_t heap_caps_get_largest_free_block(unsigned caps) {
  (void)caps; return 8U*1024U*1024U;
}

static inline void heap_caps_free(void *p) { free(p); }
