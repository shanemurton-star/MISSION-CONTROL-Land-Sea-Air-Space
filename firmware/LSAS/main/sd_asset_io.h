#pragma once
#include <stdio.h>
#include <string.h>
#include <errno.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
/* Optional artwork/map I/O must not ask SDMMC to bounce a complete PSRAM
 * image through the scarce internal DMA heap. Read bounded DMA chunks and
 * copy to the worker-owned output; neither the GUI nor tile geometry changes. */
static inline size_t sd_asset_read(FILE *file, void *output, size_t bytes) {
#ifdef ESP_PLATFORM
  enum { CHUNK = 2048 };
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) < 24U * 1024U) {
    errno = ENOMEM; return 0;
  }
  void *transfer = heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (!transfer) { errno = ENOMEM; return 0; }
  size_t done = 0;
  while (done < bytes) {
    size_t count = bytes - done;
    if (count > CHUNK) count = CHUNK;
    size_t got = fread(transfer, 1, count, file);
    memcpy((unsigned char *)output + done, transfer, got);
    done += got;
    if (got != count) break;
  }
  heap_caps_free(transfer);
  return done;
#else
  return fread(output, 1, bytes, file);
#endif
}
/* Same bound for optional worker-owned archives; the source stays in PSRAM. */
static inline size_t sd_asset_write(FILE *file,const void *input,size_t bytes) {
#ifdef ESP_PLATFORM
  if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24U*1024U){errno=ENOMEM;return 0;}
  void *transfer=heap_caps_malloc(2048,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);if(!transfer){errno=ENOMEM;return 0;}
  size_t done=0;while(done<bytes){size_t n=bytes-done;if(n>2048)n=2048;memcpy(transfer,(const unsigned char*)input+done,n);size_t sent=fwrite(transfer,1,n,file);done+=sent;if(sent!=n)break;}heap_caps_free(transfer);return done;
#else
  return fwrite(input,1,bytes,file);
#endif
}
