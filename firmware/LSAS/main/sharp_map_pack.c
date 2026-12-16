#include "sharp_map_pack.h"
#include "cJSON.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
const sharp_map_spec_t sharp_map_specs[7] = {
    {"world", "equirectangular", -180, -90, 180, 90, 576, 288, true},
    {"great-lakes", "Web Mercator", -96.5555555556, 40.8867924528,
     -71.4888888889, 49.1886792453, 564, 264, false},
    {"soo", "Web Mercator", -84.405, 46.481, -84.3, 46.526, 584, 360, false},
    {"welland", "Web Mercator", -79.78, 42.83, -78.6, 43.36, 584, 360, false},
    {"detroit", "Web Mercator", -83.52, 42.02, -82.62, 42.43, 584, 360, false},
    {"stclair", "Web Mercator", -83.15, 42.52, -81.97, 43.06, 584, 360, false},
    {"seaway", "Web Mercator", -76.5, 44, -73.5, 45.3, 584, 360, false}};
/* SHA-256, FIPS 180-4. Streaming blocks; no payload-sized scratch allocation.
 */
static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
void sharp_sha256(const void *data, size_t len, uint8_t out[32]) {
  static const uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
      0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
      0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
      0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
      0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
      0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
      0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
      0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
      0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  const uint8_t *p = data;
  size_t blocks = len / 64 + 1 + (len % 64 >= 56);
  for (size_t b = 0; b < blocks; b++) {
    uint8_t buf[64] = {0};
    size_t start = b * 64;
    for (unsigned i = 0; i < 64; i++) {
      size_t pos = start + i;
      if (pos < len)
        buf[i] = p[pos];
      else if (pos == len)
        buf[i] = 128;
    }
    if (b == blocks - 1) {
      uint64_t bits = (uint64_t)len * 8;
      for (int i = 0; i < 8; i++)
        buf[63 - i] = (uint8_t)(bits >> (i * 8));
    }
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
      w[i] = (uint32_t)buf[i * 4] << 24 | (uint32_t)buf[i * 4 + 1] << 16 |
             (uint32_t)buf[i * 4 + 2] << 8 | buf[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
      uint32_t a = w[i - 15], z = w[i - 2];
      w[i] = w[i - 16] + (rotr(a, 7) ^ rotr(a, 18) ^ (a >> 3)) + w[i - 7] +
             (rotr(z, 17) ^ rotr(z, 19) ^ (z >> 10));
    }
    uint32_t a = h[0], c = h[2], b0 = h[1], d = h[3], e = h[4], f = h[5],
             g = h[6], v = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t t = v + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) +
                   ((e & f) ^ (~e & g)) + k[i] + w[i];
      uint32_t u = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) +
                   ((a & b0) ^ (a & c) ^ (b0 & c));
      v = g;
      g = f;
      f = e;
      e = d + t;
      d = c;
      c = b0;
      b0 = a;
      a = t + u;
    }
    h[0] += a;
    h[1] += b0;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += v;
  }
  for (int i = 0; i < 32; i++)
    out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}
static cJSON *get(const cJSON *o, const char *k) {
  return cJSON_GetObjectItemCaseSensitive(o, k);
}
static bool str(const cJSON *o, const char *k, const char *s) {
  cJSON *v = get(o, k);
  return cJSON_IsString(v) && !strcmp(v->valuestring, s);
}
static bool number(const cJSON *v, int expected) {
  return cJSON_IsNumber(v) && v->valuedouble == expected;
}
static bool num(const cJSON *o, const char *k, int v) {
  return number(get(o, k), v);
}
static int hex(char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                : -1;
}
static bool structure(const char *s, size_t n) {
  int depth = 0;
  bool quote = false, escape = false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (!c)
      return false;
    if (quote) {
      if (escape)
        escape = false;
      else if (c == '\\')
        escape = true;
      else if (c == '"')
        quote = false;
    } else if (c == '"')
      quote = true;
    else if (c == '{' || c == '[') {
      if (++depth > 12)
        return false;
    } else if (c == '}' || c == ']') {
      if (--depth < 0)
        return false;
    }
  }
  return !quote && !depth;
}
static bool unique(const cJSON *v) {
  if (cJSON_IsObject(v))
    for (cJSON *a = v->child; a; a = a->next)
      for (cJSON *b = a->next; b; b = b->next)
        if (!strcmp(a->string, b->string))
          return false;
  for (cJSON *a = v->child; a; a = a->next)
    if (!unique(a))
      return false;
  return true;
}
bool sharp_catalog_parse(sharp_catalog_t *c, const char *text, size_t n) {
  if (!c || !text || n < 100 || n > 400000 || !structure(text, n))
    return false;
  memset(c, 0, sizeof(*c));
  const char *end = NULL;
  cJSON *root = cJSON_ParseWithLengthOpts(text, n, &end, false);
  bool ok = false;
  if (!root || !unique(root) ||
      !str(root, "schema", "missioncontrol.sharp-maps.v1"))
    goto done;
  while (end < text + n &&
         (*end == ' ' || *end == '\n' || *end == '\r' || *end == '\t'))
    end++;
  if (end != text + n)
    goto done;
  cJSON *f = get(root, "format"), *maps = get(root, "maps");
  if (!str(f, "encoding", "RGB565") || !str(f, "byte_order", "little") ||
      !str(f, "row_order", "top-to-bottom") || !num(f, "tile_core", 256) ||
      !num(f, "gutter", 1) || !num(f, "stored_width", 258) ||
      !num(f, "stored_height", 258) ||
      !num(f, "bytes_per_tile", SHARP_TILE_BYTES) ||
      !cJSON_IsTrue(get(f, "opaque")) || !cJSON_IsArray(maps) ||
      cJSON_GetArraySize(maps) != 7)
    goto done;
  for (cJSON *m = maps->child; m; m = m->next) {
    int id = -1;
    for (int j = 0; j < 7; j++)
      if (str(m, "id", sharp_map_specs[j].id))
        id = j;
    if (id < 0 || c->count[id])
      goto done;
    const sharp_map_spec_t *s = &sharp_map_specs[id];
    cJSON *b = get(m, "bounds_wsen"), *size = get(m, "logical_size"),
          *levels = get(m, "levels");
    if (!str(m, "coordinate_convention",
             s->endpoints
                 ? "Pixel centers: x=(lon+180)/360*(width-1), "
                   "y=(90-lat)/180*(height-1); native level scales endpoint "
                   "span by zoom."
                 : "Pixel area extent spans geographic bounds; Mercator y; "
                   "preserve original source viewBox and marker transform.") ||
        !str(m, "projection", s->projection) || !cJSON_IsArray(b) ||
        cJSON_GetArraySize(b) != 4 || !cJSON_IsArray(size) ||
        cJSON_GetArraySize(size) != 2 ||
        !number(cJSON_GetArrayItem(size, 0), s->width) ||
        !number(cJSON_GetArrayItem(size, 1), s->height))
      goto done;
    double bounds[4] = {s->w, s->s, s->e, s->n};
    for (int j = 0; j < 4; j++) {
      cJSON *v = cJSON_GetArrayItem(b, j);
      if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) ||
          fabs(v->valuedouble - bounds[j]) > 1e-8)
        goto done;
    }
    if (!cJSON_IsArray(levels) ||
        cJSON_GetArraySize(levels) != (id < 2 ? 4 : 3))
      goto done;
    for (cJSON *l = levels->child; l; l = l->next) {
      int z = 0;
      for (int i = 0; i < (id < 2 ? 4 : 3); i++)
        if (num(l, "zoom", 1 << i))
          z = 1 << i;
      if (!z)
        goto done;
      int index = 0;
      while ((1 << index) != z)
        index++;
      sharp_level_t *t = &c->levels[id][index];
      if (t->zoom)
        goto done;
      int w = s->endpoints ? (s->width - 1) * z + 1 : s->width * z,
          h = s->endpoints ? (s->height - 1) * z + 1 : s->height * z,
          cols = (w + 255) / 256, rows = (h + 255) / 256, count = cols * rows;
      if (!num(l, "width", w) || !num(l, "height", h) ||
          !num(l, "columns", cols) || !num(l, "rows", rows) ||
          c->tiles + (unsigned)count > SHARP_MAX_TILES)
        goto done;
      cJSON *tiles = get(l, "tiles");
      if (!cJSON_IsArray(tiles) || cJSON_GetArraySize(tiles) != count)
        goto done;
      *t = (sharp_level_t){z, w, h, cols, rows, (int)c->tiles};
      bool seen[192] = {0};
      if (count > 192)
        goto done;
      for (cJSON *a = tiles->child; a; a = a->next) {
        cJSON *cx = get(a, "x"), *cy = get(a, "y");
        if (!cJSON_IsNumber(cx) || !cJSON_IsNumber(cy) || cx->valuedouble < 0 ||
            cx->valuedouble >= cols || cy->valuedouble < 0 ||
            cy->valuedouble >= rows)
          goto done;
        int x = cx->valueint, y = cy->valueint;
        if (cx->valuedouble != x || cy->valuedouble != y || seen[y * cols + x])
          goto done;
        seen[y * cols + x] = true;
        int vw = w - x * 256, vh = h - y * 256;
        if (vw > 256)
          vw = 256;
        if (vh > 256)
          vh = 256;
        char path[80];
        snprintf(path, sizeof(path), "%s/%dx/%d_%d.rgb565", s->id, z, x, y);
        if (!str(a, "file", path) || !num(a, "bytes", SHARP_TILE_BYTES) ||
            !num(a, "valid_width", vw) || !num(a, "valid_height", vh))
          goto done;
        cJSON *sha = get(a, "sha256");
        if (!cJSON_IsString(sha) || strlen(sha->valuestring) != 64)
          goto done;
        for (int k = 0; k < 32; k++) {
          int hi = hex(sha->valuestring[k * 2]),
              lo = hex(sha->valuestring[k * 2 + 1]);
          if (hi < 0 || lo < 0)
            goto done;
          c->sha[t->offset + y * cols + x][k] = (uint8_t)(hi * 16 + lo);
        }
      }
      c->tiles += count;
      c->count[id]++;
    }
  }
  ok = c->tiles == 861;
done:
  cJSON_Delete(root);
  if (!ok)
    memset(c, 0, sizeof(*c));
  return ok;
}
const sharp_level_t *sharp_level(const sharp_catalog_t *c,
                                 const sharp_viewport_t *v) {
  if (!c || !v || v->map < 0 || v->map >= 7 || !isfinite(v->sx) ||
      !isfinite(v->sy) || v->sx <= 0 || v->sy <= 0)
    return NULL;
  unsigned i = 0;
  double scale = fmax(v->sx, v->sy);
  while (i + 1 < c->count[v->map] && c->levels[v->map][i].zoom < scale * .99)
    i++;
  return c->count[v->map] ? &c->levels[v->map][i] : NULL;
}
static const uint8_t *tile(sharp_cache_t *c, int map, const sharp_level_t *l,
                           int x, int y) {
  for (int i = 0; i < SHARP_CACHE_SLOTS; i++) {
    sharp_slot_t *s = &c->slots[i];
    if (s->valid && s->map == map && s->zoom == l->zoom && s->x == x &&
        s->y == y) {
      s->used = ++c->tick;
      c->hits++;
      return s->pixels;
    }
  }
  int oldest = 0;
  for (int i = 0; i < SHARP_CACHE_SLOTS; i++) {
    if (!c->slots[i].valid) {
      oldest = i;
      break;
    }
    if (c->slots[i].used < c->slots[oldest].used)
      oldest = i;
  }
  sharp_slot_t *s = &c->slots[oldest];
  s->valid = false;
  if (!s->pixels) {
    s->pixels = c->alloc(SHARP_TILE_BYTES);
    if (!s->pixels) {
      c->failures++;
      return NULL;
    }
    c->pixel_bytes += SHARP_TILE_BYTES;
  }
  char name[80];
  snprintf(name, sizeof(name), "%s/%dx/%d_%d.rgb565", sharp_map_specs[map].id,
           l->zoom, x, y);
  uint8_t sha[32];
  if (!c->read(c->context, name, s->pixels, SHARP_TILE_BYTES)) {
    c->failures++;
    return NULL;
  }
  c->reads++;
  sharp_sha256(s->pixels, SHARP_TILE_BYTES, sha);
  if (memcmp(sha, c->catalog->sha[l->offset + y * l->columns + x], 32)) {
    c->failures++;
    return NULL;
  }
  s->map = map;
  s->zoom = l->zoom;
  s->x = x;
  s->y = y;
  s->used = ++c->tick;
  s->valid = true;
  return s->pixels;
}
static unsigned sample(const uint8_t *p, int x, int y) {
  size_t i = ((size_t)y * 258 + x) * 2;
  return p[i] | ((unsigned)p[i + 1] << 8);
}
bool sharp_compose(sharp_cache_t *c, const sharp_viewport_t *v, uint8_t *out,
                   int *detail) {
  const sharp_level_t *l = sharp_level(c ? c->catalog : NULL, v);
  if (!l || !out || v->width < 1 || v->height < 1 || v->width > 640 ||
      v->height > 400 || !isfinite(v->x) || !isfinite(v->y) ||
      fabs(v->x) > 100000 || fabs(v->y) > 100000 || v->sx > 16 || v->sy > 16 ||
      v->sx < .01 || v->sy < .01)
    return false;
  bool endpoints = sharp_map_specs[v->map].endpoints;
  const uint8_t *p = NULL;
  int lastx = -1, lasty = -1;
  for (int y = 0; y < v->height; y++) {
    if (c->cancelled && c->cancelled(c->context))
      return false;
    double fy = ((y + (endpoints ? 0 : .5) - v->y) / v->sy) * l->zoom -
                (endpoints ? 0 : .5);
    if (fy < 0)
      fy = 0;
    if (fy > l->height - 1)
      fy = l->height - 1;
    int iy = (int)floor(fy), ty = iy / 256;
    unsigned wy = (unsigned)lround((fy - iy) * 256);
    for (int x = 0; x < v->width; x++) {
      double fx = ((x + (endpoints ? 0 : .5) - v->x) / v->sx) * l->zoom -
                  (endpoints ? 0 : .5);
      if (fx < 0)
        fx = 0;
      if (fx > l->width - 1)
        fx = l->width - 1;
      double logical_x = (x + (endpoints ? 0 : .5) - v->x) / v->sx,
             logical_y = (y + (endpoints ? 0 : .5) - v->y) / v->sy;
      const sharp_map_spec_t *spec = &sharp_map_specs[v->map];
      if (logical_x < 0 || logical_y < 0 ||
          logical_x > (endpoints ? spec->width - 1 : spec->width) ||
          logical_y > (endpoints ? spec->height - 1 : spec->height)) {
        size_t k = ((size_t)y * v->width + x) * 2;
        out[k] = 0x06;
        out[k + 1] = 0x01;
        continue;
      }
      int ix = (int)floor(fx), tx = ix / 256;
      unsigned wx = (unsigned)lround((fx - ix) * 256);
      if (tx != lastx || ty != lasty) {
        p = tile(c, v->map, l, tx, ty);
        if (!p)
          return false;
        lastx = tx;
        lasty = ty;
      }
      int xx = ix % 256 + 1, yy = iy % 256 + 1;
      unsigned values[4] = {sample(p, xx, yy), sample(p, xx + 1, yy),
                            sample(p, xx, yy + 1), sample(p, xx + 1, yy + 1)},
               rgb = 0;
      for (int channel = 0; channel < 3; channel++) {
        unsigned shift = channel == 0   ? 11
                         : channel == 1 ? 5
                                        : 0,
                 mask = channel == 1 ? 63 : 31;
        unsigned a = ((values[0] >> shift) & mask) * (256 - wx) +
                     ((values[1] >> shift) & mask) * wx,
                 b = ((values[2] >> shift) & mask) * (256 - wx) +
                     ((values[3] >> shift) & mask) * wx;
        rgb |= (((a * (256 - wy) + b * wy + 32768) >> 16) & mask) << shift;
      }
      size_t i = ((size_t)y * v->width + x) * 2;
      out[i] = (uint8_t)rgb;
      out[i + 1] = (uint8_t)(rgb >> 8);
    }
    if (c->yield)
      c->yield(c->context);
  }
  if (detail)
    *detail = l->zoom;
  return true;
}
void sharp_cache_clear(sharp_cache_t *c, void (*release)(void *)) {
  for (int i = 0; i < SHARP_CACHE_SLOTS; i++) {
    release(c->slots[i].pixels);
    memset(&c->slots[i], 0, sizeof(c->slots[i]));
  }
  c->pixel_bytes = 0;
}
