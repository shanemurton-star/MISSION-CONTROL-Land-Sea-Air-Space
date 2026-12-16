#include "cJSON.h"
#include "sharp_map_pack.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char base[1024];
static bool failed, corrupt;
static int allocations, fail_after = -1;
static void *allocate(size_t n) {
  if (fail_after >= 0 && allocations++ >= fail_after)
    return NULL;
  return malloc(n);
}
static bool read_tile(void *ctx, const char *name, void *data, size_t n) {
  (void)ctx;
  if (failed)
    return false;
  char p[1200];
  snprintf(p, sizeof(p), "%s/%s", base, name);
  FILE *f = fopen(p, "rb");
  if (!f)
    return false;
  bool ok = fread(data, 1, n, f) == n && fgetc(f) == EOF;
  fclose(f);
  if (corrupt)
    ((char *)data)[123] ^= 1;
  return ok;
}
static void mutation(sharp_catalog_t *c, const char *json, const char *needle,
                     const char *replacement) {
  char *s = strdup(json);
  char *p = strstr(s, needle);
  assert(p && strlen(needle) == strlen(replacement));
  memcpy(p, replacement, strlen(needle));
  assert(!sharp_catalog_parse(c, s, strlen(s)));
  free(s);
}
int main(int argc, char **argv) {
  assert(argc == 3);
  snprintf(base, sizeof(base), "%s", argv[1]);
  char path[1200];
  snprintf(path, sizeof(path), "%s/manifest.json", base);
  FILE *f = fopen(path, "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  char *text = calloc(n + 1, 1);
  assert(fread(text, 1, n, f) == (size_t)n);
  fclose(f);
  sharp_catalog_t *c = malloc(sizeof(*c));
  assert(sharp_catalog_parse(c, text, n));
  assert(c->tiles == 861);
  uint8_t sha[32];
  sharp_sha256("abc", 3, sha);
  static const uint8_t expected[32] = {
      0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
      0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
      0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
  assert(!memcmp(sha, expected, 32));
  mutation(c, text, "missioncontrol.sharp-maps.v1",
           "missioncontrol.sharp-maps.v9");
  mutation(c, text, "\"little\"", "\"bigxxx\"");
  mutation(c, text, "world/1x/0_0.rgb565", "../xx/1x/0_0.rgb565");
  mutation(c, text, "\"gutter\": 1", "\"gutter\": 0");
  mutation(c, text, "\"stored_width\": 258", "\"stored_width\": 259");
  mutation(c, text, "\"width\": 576", "\"width\": 577");
  mutation(c, text, "\"valid_width\": 256", "\"valid_width\": 255");
  mutation(c, text, "\"bytes\": 133128", "\"bytes\": 133129");
  mutation(c, text, "-180", "-181");
  mutation(c, text, "Web Mercator", "Web Xercator");
  assert(!sharp_catalog_parse(c, "[[[[[[[[[[[[[{}]]]]]]]]]]]]]", 28));
  assert(sharp_catalog_parse(c, text, n));
  sharp_cache_t cache = {.catalog = c, .read = read_tile, .alloc = allocate};
  uint8_t *out = malloc(640 * 400 * 2);
  int detail;
  for (int map = 0; map < 7; map++)
    for (int zoom = 1; zoom <= 4; zoom *= 2) {
      sharp_viewport_t v = {map,  576, 288, -100.25 * zoom, -80.375 * zoom,
                            zoom, zoom};
      assert(sharp_compose(&cache, &v, out, &detail) && detail == zoom);
      char dest[1200];
      snprintf(dest, sizeof(dest), "%s/%s-%dx.rgb565", argv[2],
               sharp_map_specs[map].id, zoom);
      f = fopen(dest, "wb");
      assert(f && fwrite(out, 2, 576 * 288, f) == 576 * 288);
      fclose(f);
      assert(cache.pixel_bytes <= SHARP_CACHE_SLOTS * SHARP_TILE_BYTES);
    }
  assert(cache.reads > SHARP_CACHE_SLOTS);
  sharp_viewport_t v = {SHARP_WORLD, 576, 288, 0, 0, 1, 1};
  sharp_cache_clear(&cache, free);
  failed = true;
  assert(!sharp_compose(&cache, &v, out, &detail));
  failed = false;
  corrupt = true;
  assert(!sharp_compose(&cache, &v, out, &detail));
  corrupt = false;
  sharp_cache_clear(&cache, free);
  fail_after = 0;
  assert(!sharp_compose(&cache, &v, out, &detail));
  fail_after = -1;
  assert(sharp_compose(&cache, &v, out, &detail));
  unsigned reads = cache.reads;
  assert(sharp_compose(&cache, &v, out, &detail));
  assert(cache.reads == reads);
  v.width = INT32_MAX;
  assert(!sharp_compose(&cache, &v, out, &detail));
  sharp_cache_clear(&cache, free);
  printf(
      "PASS: manifest rejection, SHA, all 21 map/zoom frames, seams/partial "
      "cores, 8-slot eviction, I/O/corrupt/alloc failures; reads=%u hits=%u\n",
      cache.reads, cache.hits);
  free(c);
  free(text);
  free(out);
  return 0;
}
