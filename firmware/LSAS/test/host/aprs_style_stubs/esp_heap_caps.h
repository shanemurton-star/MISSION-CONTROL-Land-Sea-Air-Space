#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
static inline void *heap_caps_calloc(size_t n,size_t s,unsigned c){(void)c;return calloc(n,s);}
static inline void *heap_caps_malloc(size_t n,unsigned c){(void)c;return malloc(n);}

#define MALLOC_CAP_INTERNAL 4
extern size_t test_internal_free;
static inline size_t heap_caps_get_free_size(unsigned caps){(void)caps;return test_internal_free;}
static inline size_t heap_caps_get_largest_free_block(unsigned caps){(void)caps;return 128U*1024U;}
