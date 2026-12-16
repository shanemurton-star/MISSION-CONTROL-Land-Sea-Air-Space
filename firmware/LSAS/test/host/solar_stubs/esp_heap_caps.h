#pragma once
#include "../art_stubs/esp_heap_caps.h"
#include <string.h>
static inline void *heap_caps_calloc(size_t n,size_t size,unsigned caps){void*p=heap_caps_malloc(n*size,caps);if(p)memset(p,0,n*size);return p;}
