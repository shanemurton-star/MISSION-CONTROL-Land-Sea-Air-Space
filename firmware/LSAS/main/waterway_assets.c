#include "waterway_assets.h"
#include <stdio.h>
#include <string.h>
static uint32_t u32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}
static int16_t i16(const uint8_t *p) {
  return (int16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8);
}
bool waterway_asset_valid(const uint8_t *p, size_t n, unsigned region) {
  if (!p || region >= 5 || n < 24 || u32(p) != 0x31504D57U || u32(p + 4) != 1 ||
      u32(p + 8) != region || (u32(p + 12) != 1 && u32(p + 12) != 2))
    return false;
  unsigned count = u32(p + 16);
  if (!count || count > WATERWAY_ASSET_MAX_SEGMENTS ||
      n != 24 + (size_t)count * 8)
    return false;
  uint32_t hash = 2166136261U;
  for (size_t i = 24; i < n; i++)
    hash = (hash ^ p[i]) * 16777619U;
  if (hash != u32(p + 20))
    return false;
  for (size_t i = 24; i < n; i += 2) {
    int v = i16(p + i);
    if (v < 0 || v > 10000)
      return false;
  }
  return true;
}
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "sd_storage.h"
#include <stdatomic.h>
#include <stdlib.h>
typedef struct {
  waterway_geography_t map;
  unsigned source;
  int16_t segments[][4];
} loaded_t;
static _Atomic(loaded_t *) maps[5];
static void worker(void *unused) {
  (void)unused;
  const char *names[] = {"soo", "welland", "detroit", "stclair", "seaway"};
  for (unsigned i = 0; i < 5; i++) {
    char path[64];
    snprintf(path, sizeof(path), "waterways/%s.wmap", names[i]);
    size_t size;
    if (sd_storage_blob_size(path, &size) != ESP_OK || size < 24 ||
        size > 24 + WATERWAY_ASSET_MAX_SEGMENTS * 8)
      continue;
    uint8_t *bytes =
        heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!bytes)
      continue;
    if (sd_storage_read_blob(path, bytes, size) != ESP_OK ||
        !waterway_asset_valid(bytes, size, i)) {
      free(bytes);
      continue;
    }
    unsigned count = u32(bytes + 16);
    loaded_t *m = heap_caps_calloc(1, sizeof(*m) + count * 8,
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (m) {
      m->map = waterway_geography[i];
      m->source = u32(bytes + 12);
      m->map.count = count;
      for (unsigned n = 0; n < count; n++)
        for (unsigned c = 0; c < 4; c++)
          m->segments[n][c] = i16(bytes + 24 + n * 8 + c * 2);
      m->map.segments = (const int16_t (*)[4])m->segments;
      atomic_store_explicit(&maps[i], m, memory_order_release);
    }
    free(bytes);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  vTaskDeleteWithCaps(NULL);
}
void waterway_assets_start(void) {
  static bool started;
  if (started)
    return;
  started = xTaskCreateWithCaps(worker, "waterway_assets", 6144, NULL, 1, NULL,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
}
const waterway_geography_t *waterway_asset_get(unsigned region) {
  if (region >= 5)
    return NULL;
  loaded_t *m = atomic_load_explicit(&maps[region], memory_order_acquire);
  return m ? &m->map : &waterway_geography[region];
}
const char *waterway_asset_source(unsigned region) {
  if (region >= 5)
    return "Unavailable";
  loaded_t *m = atomic_load_explicit(&maps[region], memory_order_acquire);
  return m ? (m->source == 1
                  ? "OpenStreetMap contributors / ODbL / "
                    "openstreetmap.org/copyright"
                  : "NOAA geographic extract / not a navigation chart")
           : "Natural Earth / coarse context / detailed canal maps unavailable";
}
#else
void waterway_assets_start(void) {}
const waterway_geography_t *waterway_asset_get(unsigned region) {
  return region < 5 ? &waterway_geography[region] : NULL;
}
const char *waterway_asset_source(unsigned region) {
  (void)region;
  return "Natural Earth / coarse context / detailed canal maps unavailable";
}
#endif
