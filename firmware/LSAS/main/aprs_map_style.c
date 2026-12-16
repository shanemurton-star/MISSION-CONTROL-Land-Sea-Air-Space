#include "aprs_map_style.h"
#include "aprs_map_palette.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "map_tile_owner.h"
#include "png.h"
#include "sd_storage.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PIXELS (256U * 256U * 2U)
static SemaphoreHandle_t mutex;
static bool busy, waiting_memory;
static uint32_t active;
static uint32_t failed;
static int64_t failed_at,paused_at,memory_next_try;
static uint32_t attempt_generation;
static unsigned failures,memory_attempts;
static int64_t queued_at;
static pota_map_result_t published, pending;
static pota_map_lease_t *owner, *raw_owner;
typedef struct {
  const uint8_t *data;
  size_t size, offset;
  uint16_t *out;
  uint8_t row[1024];
} decoder_t;
static void *png_alloc(png_structp p, png_alloc_size_t n) {
  (void)p;
  return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static void style_png_free(png_structp p, void *ptr) {
  (void)p;
  free(ptr);
}
static void png_read(png_structp p, png_bytep dst, png_size_t n) {
  decoder_t *d = png_get_io_ptr(p);
  if (n > d->size - d->offset)
    png_error(p, "Truncated tile");
  memcpy(dst, d->data + d->offset, n);
  d->offset += n;
}
static bool decode(const pota_map_tile_t *tile, uint16_t *out) {
  decoder_t *d =
      heap_caps_calloc(1, sizeof(*d), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!d)
    return false;
  d->data = tile->data;
  d->size = tile->size;
  d->out = out;
  png_structp p = png_create_read_struct_2(
      PNG_LIBPNG_VER_STRING, NULL, NULL, NULL, NULL, png_alloc, style_png_free);
  png_infop info = p ? png_create_info_struct(p) : NULL;
  if (!p || !info) {
    if (p)
      png_destroy_read_struct(&p, NULL, NULL);
    free(d);
    return false;
  }
  if (setjmp(png_jmpbuf(p))) {
    png_destroy_read_struct(&p, &info, NULL);
    free(d);
    return false;
  }
  png_set_read_fn(p, d, png_read);
  png_set_user_limits(p, 256, 256);
  png_set_chunk_malloc_max(p, 65536);
  png_set_chunk_cache_max(p, 32);
  png_set_keep_unknown_chunks(p, PNG_HANDLE_CHUNK_NEVER, NULL, 0);
  png_read_info(p, info);
  if (png_get_image_width(p, info) != 256 ||
      png_get_image_height(p, info) != 256)
    png_error(p, "Tile dimensions");
  int type = png_get_color_type(p, info), depth = png_get_bit_depth(p, info);
  if (depth == 16)
    png_set_strip_16(p);
  if (type == PNG_COLOR_TYPE_PALETTE)
    png_set_palette_to_rgb(p);
  if (type == PNG_COLOR_TYPE_GRAY && depth < 8)
    png_set_expand_gray_1_2_4_to_8(p);
  if (png_get_valid(p, info, PNG_INFO_tRNS))
    png_set_tRNS_to_alpha(p);
  if (type == PNG_COLOR_TYPE_GRAY || type == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(p);
  if (!(type & PNG_COLOR_MASK_ALPHA) && !png_get_valid(p, info, PNG_INFO_tRNS))
    png_set_add_alpha(p, 255, PNG_FILLER_AFTER);
  if (png_get_interlace_type(p, info) != PNG_INTERLACE_NONE)
    png_error(p, "Interlaced tile unsupported");
  png_read_update_info(p, info);
  if (png_get_rowbytes(p, info) != 1024)
    png_error(p, "Tile format");
  for (unsigned y = 0; y < 256; y++) {
    png_read_row(p, d->row, NULL);
    for (unsigned x = 0; x < 256; x++) {
      uint8_t *c = &d->row[x * 4];
      out[y * 256 + x] = aprs_map_color(c[0], c[1], c[2]);
    }
    if (!(y % 32))
      vTaskDelay(1);
  }
  png_read_end(p, NULL);
  png_destroy_read_struct(&p, &info, NULL);
  free(d);
  return true;
}
static uint32_t hash(const uint8_t *p, size_t n) {
  uint32_t h = 2166136261;
  for (size_t i = 0; i < n; i++)
    h = (h ^ p[i]) * 16777619;
  return h;
}
typedef struct {
  uint32_t magic, version, raw_hash, pixels, styled_hash;
  uint16_t data[256 * 256];
} cache_t;
static void work(void *unused) {
  (void)unused;
  int64_t start = esp_timer_get_time();
  pota_map_result_t map = pending;
  pota_map_lease_t *raw = raw_owner, *next = map_tile_owner_create();
  bool ok = next != NULL && map.tile_count > 0 &&
            map.tile_count <= POTA_MAP_MAX_TILES;
  bool cancelled = false;
  unsigned cache_hits=0,decoded=0;
  int64_t queued_us=start-queued_at,cache_us=0,decode_us=0,write_us=0;
  cache_t *cache =
      heap_caps_malloc(sizeof(*cache), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!cache)
    ok = false;
  for (unsigned i = 0; ok && i < map.tile_count; i++) {
    if (!__atomic_load_n(&active, __ATOMIC_RELAXED)) {
      cancelled = true;
      ok = false;
      break;
    }
    const pota_map_tile_t tile = map.tiles[i];
    if (!tile.data || !tile.size) {
      ok = false;
      break;
    }
    int n = 1 << map.zoom;
    int x = (int)floor((map.left_world_pixel + tile.x) / 256);
    x = (x % n + n) % n;
    int y = (int)floor((map.top_world_pixel + tile.y) / 256);
    char path[80];
    snprintf(path, sizeof(path), "pota/aprs_v%u_%u_%d_%d.bin",
             APRS_MAP_STYLE_VERSION, map.zoom, x, y);
    uint32_t crc = hash(tile.data, tile.size);
    int64_t phase=esp_timer_get_time();
    bool cached =
        sd_storage_read_blob_wait(path, cache, sizeof(*cache),20) == ESP_OK &&
        cache->magic == 0x41505253 &&
        cache->version == APRS_MAP_STYLE_VERSION && cache->raw_hash == crc &&
        cache->pixels == PIXELS &&
        cache->styled_hash == hash((const uint8_t *)cache->data, PIXELS);
    cache_us+=esp_timer_get_time()-phase;
    if(cached)cache_hits++;
    if (!cached) {
      decoded++;
      phase=esp_timer_get_time();
      if (!decode(&tile, cache->data)) {
        ok = false;
        break;
      }
      decode_us+=esp_timer_get_time()-phase;
      cache->magic = 0x41505253;
      cache->version = APRS_MAP_STYLE_VERSION;
      cache->raw_hash = crc;
      cache->pixels = PIXELS;
      cache->styled_hash = hash((const uint8_t *)cache->data, PIXELS);
      phase=esp_timer_get_time();(void)sd_storage_write_blob_wait(path, cache, sizeof(*cache),20);write_us+=esp_timer_get_time()-phase;
    }
    uint16_t *pixels =
        heap_caps_malloc(PIXELS, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) {
      ok = false;
      break;
    }
    memcpy(pixels, cache->data, PIXELS);
    if (!map_tile_owner_adopt(next, i, pixels)) {
      free(pixels);
      ok = false;
      break;
    }
    map.tiles[i].data = (const uint8_t *)pixels;
    map.tiles[i].size = PIXELS;
  }
  free(cache);
  pota_service_release_map(raw);
  xSemaphoreTake(mutex, portMAX_DELAY);
  pota_map_lease_t *old = NULL;
  if (ok && __atomic_load_n(&active, __ATOMIC_RELAXED)) {
    old = owner;
    owner = next;
    map.rgb565 = true;
    published = map;
  } else {
    if (ok) {
      map_tile_owner_release(next);
      next = NULL;
    }
    if (!ok && !cancelled) {
      failures++;failed = map.generation;
      failed_at = esp_timer_get_time();
    }
  }
  busy = false;
  xSemaphoreGive(mutex);
  map_tile_owner_release(ok ? old : next);
  ESP_LOGI("aprs_style", "generation=%lu ready=%u tiles=%u elapsed_ms=%lld cache_hits=%u decoded=%u queued_ms=%lld cache_check_ms=%lld decode_ms=%lld cache_write_ms=%lld",
           (unsigned long)map.generation, ok, (unsigned)map.tile_count,
           (esp_timer_get_time() - start) / 1000,cache_hits,decoded,queued_us/1000,cache_us/1000,decode_us/1000,write_us/1000);
  vTaskDeleteWithCaps(NULL);
}
bool aprs_map_style_acquire(uint32_t generation, pota_map_result_t *out,
                            pota_map_lease_t **lease) {
  if (!mutex)
    mutex = xSemaphoreCreateMutex();
  if (!mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return false;
  __atomic_store_n(&active, 1, __ATOMIC_RELAXED);
  paused_at=0;
  if(attempt_generation!=generation){attempt_generation=generation;failures=memory_attempts=0;memory_next_try=0;}
  if (owner && published.generation == generation) {
    *out = published;
    *lease = owner;
    map_tile_owner_retain(owner);
    xSemaphoreGive(mutex);
    return true;
  }
  if(failures>=6||memory_attempts>=6||esp_timer_get_time()<memory_next_try){xSemaphoreGive(mutex);return false;}
  if (!busy &&
      !(failed == generation && esp_timer_get_time() - failed_at < 30000000)) {
    /* Tile buffers, decoder and stack use PSRAM. Keep only the shared SD
     * transfer reserve in internal memory; no 72 KiB task-start gate. */
    waiting_memory = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 24U*1024U;
    if (waiting_memory) {
      memory_attempts++;memory_next_try=esp_timer_get_time()+5000000;
      xSemaphoreGive(mutex);
      return false;
    }
    pota_map_result_t raw;
    pota_map_lease_t *ref = NULL;
    if (pota_service_acquire_map(&raw, &ref)) {
      if (raw.generation == generation) {
        pending = raw;queued_at=esp_timer_get_time();
        raw_owner = ref;
        busy = true;
        if (xTaskCreateWithCaps(work, "aprs_style", 8192, NULL, 1, NULL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT) != pdPASS) {
          busy = false;failures++;failed=generation;failed_at=esp_timer_get_time();
          pota_service_release_map(ref);
        }
      } else
        pota_service_release_map(ref);
    }
  }
  xSemaphoreGive(mutex);
  return false;
}

void aprs_map_style_pause(void) {
  __atomic_store_n(&active,0,__ATOMIC_RELAXED);
  if(mutex&&xSemaphoreTake(mutex,0)==pdTRUE){paused_at=esp_timer_get_time();failures=memory_attempts=0;memory_next_try=0;xSemaphoreGive(mutex);}
}
void aprs_map_style_maintenance(void) {
  if(!mutex||xSemaphoreTake(mutex,0)!=pdTRUE)return;
  pota_map_lease_t *old=NULL;
  if(!__atomic_load_n(&active,__ATOMIC_RELAXED)&&owner&&!paused_at)paused_at=esp_timer_get_time();
  if(!__atomic_load_n(&active,__ATOMIC_RELAXED)&&owner&&paused_at&&esp_timer_get_time()-paused_at>=30000000){old=owner;owner=NULL;memset(&published,0,sizeof(published));paused_at=0;}
  xSemaphoreGive(mutex);map_tile_owner_release(old);
}

void aprs_map_style_discard(void) {
  __atomic_store_n(&active, 0, __ATOMIC_RELAXED);
  if (!mutex)
    return;
  if (xSemaphoreTake(mutex, 0) != pdTRUE)
    return;
  pota_map_lease_t *old = owner;
  owner = NULL;failures=memory_attempts=0;memory_next_try=0;
  memset(&published, 0, sizeof(published));
  xSemaphoreGive(mutex);
  map_tile_owner_release(old);
}

void aprs_map_style_feedback(char *out, size_t n) {
  if (!out || !n)
    return;
  snprintf(out, n, "STYLING REGIONAL MAP...");
  if (!mutex || xSemaphoreTake(mutex, 0) != pdTRUE)
    return;
  if(failures>=6||memory_attempts>=6)
    snprintf(out,n,"Map unavailable / resources or tile data; reopen to retry");
  else if (waiting_memory)
    snprintf(out, n, "MAP STYLE / WAITING FOR MEMORY");
  else if (!busy && failed) {
    int64_t left = 30 - (esp_timer_get_time() - failed_at) / 1000000;
    if (left < 0)
      left = 0;
    snprintf(out, n, "MAP STYLE RETRY / %lld s", left);
  }
  xSemaphoreGive(mutex);
}
