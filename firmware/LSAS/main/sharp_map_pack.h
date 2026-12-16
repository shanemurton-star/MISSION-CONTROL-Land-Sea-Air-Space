#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SHARP_TILE_BYTES (258u * 258u * 2u)
#define SHARP_CACHE_SLOTS 8
#define SHARP_MAP_COUNT 7
#define SHARP_MAX_TILES 1024
/* Full regional extents only. Cropped fallback art is never registered here. */
typedef enum {
  SHARP_WORLD,
  SHARP_LAKES,
  SHARP_SOO,
  SHARP_WELLAND,
  SHARP_DETROIT,
  SHARP_STCLAIR,
  SHARP_SEAWAY
} sharp_map_id_t;
typedef struct {
  const char *id, *projection;
  double w, s, e, n;
  int width, height;
  bool endpoints;
} sharp_map_spec_t;
extern const sharp_map_spec_t sharp_map_specs[SHARP_MAP_COUNT];
typedef struct {
  int zoom, width, height, columns, rows, offset;
} sharp_level_t;
typedef struct {
  sharp_level_t levels[7][4];
  unsigned count[7], tiles;
  uint8_t sha[SHARP_MAX_TILES][32];
} sharp_catalog_t;
bool sharp_catalog_parse(sharp_catalog_t *, const char *, size_t);
void sharp_sha256(const void *, size_t, uint8_t out[32]);
typedef struct {
  sharp_map_id_t map;
  int width, height;
  double x, y, sx, sy;
} sharp_viewport_t;
typedef struct {
  bool valid;
  int map, zoom, x, y;
  uint32_t used;
  uint8_t *pixels;
} sharp_slot_t;
typedef bool (*sharp_read_fn)(void *, const char *, void *, size_t);
typedef void *(*sharp_alloc_fn)(size_t);
typedef struct {
  sharp_catalog_t *catalog;
  sharp_slot_t slots[SHARP_CACHE_SLOTS];
  uint32_t tick;
  sharp_read_fn read;
  void *context;
  sharp_alloc_fn alloc;
  void (*yield)(void *);
  bool (*cancelled)(void *);
  unsigned reads, hits, failures;
  size_t pixel_bytes;
} sharp_cache_t;
const sharp_level_t *sharp_level(const sharp_catalog_t *,
                                 const sharp_viewport_t *);
/* Worker only. Output is exactly the viewport, RGB565 LE, width*2 stride. */
bool sharp_compose(sharp_cache_t *, const sharp_viewport_t *, uint8_t *,
                   int *level);
void sharp_cache_clear(sharp_cache_t *, void (*release)(void *));
