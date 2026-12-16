#include "sharp_map.h"
#include "sd_asset_io.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include "src/misc/lv_area_private.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "sd_storage.h"
static portMUX_TYPE mutex = portMUX_INITIALIZER_UNLOCKED;
#define LOCK() taskENTER_CRITICAL(&mutex)
#define UNLOCK() taskEXIT_CRITICAL(&mutex)
static void *pixels_alloc(size_t n) {
  return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static void release(void *p) { heap_caps_free(p); }
static uint64_t clock_ms(void) { return esp_timer_get_time() / 1000; }
static void nap(unsigned n) { vTaskDelay(pdMS_TO_TICKS(n ? n : 1)); }
#else
#include <pthread.h>
#include <time.h>
#include <unistd.h>
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&mutex)
#define UNLOCK() pthread_mutex_unlock(&mutex)
static atomic_bool fail_storage, fail_alloc, stop;
static atomic_uint host_generation = 1;
static char host_root[1024];
static pthread_t thread;
static void *pixels_alloc(size_t n) {
  return atomic_load(&fail_alloc) ? NULL : malloc(n);
}
static void release(void *p) { free(p); }
static uint64_t clock_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void nap(unsigned n) { usleep(n * 1000); }
#endif
#define CLIENTS 3
#define FRAME_BUDGET (2u * 1024u * 1024u)
typedef struct frame {
  atomic_uint refs;
  sharp_viewport_t viewport;
  int detail;
  unsigned revision;
  size_t bytes;
  bool alpha;
  uint8_t pixels[];
} frame_t;
struct sharp_map_view {
  atomic_uint refs;
  bool closed, dirty, busy;
  atomic_bool editorial_world, editorial_lakes;
  unsigned revision, working, failures;
  uint64_t due;
  sharp_viewport_t desired;
  frame_t *published, *front;
  char state[80], shown[80], prefix[32];
  lv_obj_t *owner, *label, *fallback;
  lv_timer_t *timer;
  lv_image_dsc_t image;
};
static sharp_map_view_t *clients[CLIENTS];
static bool running;
static unsigned worker_attempts;
static atomic_size_t frame_bytes, peak_frame_bytes;
static sharp_map_metrics_t metrics;
static sharp_cache_t cache;
static uint32_t generation;
static bool catalog_ready;
static char pack_dir[40] = "sharp-v1";
static atomic_bool editorial_pack;
static bool editorial_rejected;
static uint32_t editorial_rejected_generation;
static sharp_catalog_t *catalog;
static uint64_t idle_since;
static unsigned read_ms_max;
/* Worker-only diagnostic; never infer invalid SD content from a failed read. */
static int last_read_error;
static void frame_drop(frame_t *f) {
  if (f && atomic_fetch_sub(&f->refs, 1) == 1) {
    atomic_fetch_sub(&frame_bytes, f->bytes);
    release(f);
  }
}
static void client_drop(sharp_map_view_t *v) {
  if (atomic_fetch_sub(&v->refs, 1) == 1) {
    frame_drop(v->published);
    release(v);
  }
}
static frame_t *frame_new(const sharp_viewport_t *p, bool alpha) {
  size_t n = sizeof(frame_t) + (size_t)p->width * p->height * (alpha ? 3 : 2),
         old = atomic_load(&frame_bytes);
  do {
    if (n > FRAME_BUDGET - old)
      return NULL;
  } while (!atomic_compare_exchange_weak(&frame_bytes, &old, old + n));
  size_t peak = atomic_load(&peak_frame_bytes);
  while (peak < old + n &&
         !atomic_compare_exchange_weak(&peak_frame_bytes, &peak, old + n)) {
  }
  frame_t *f = pixels_alloc(n);
  if (!f) {
    atomic_fetch_sub(&frame_bytes, n);
    return NULL;
  }
  memset(f, 0, sizeof(*f));
  atomic_init(&f->refs, 1);
  f->viewport = *p;
  f->bytes = n;
  f->alpha = alpha;
  return f;
}
static bool storage_open(const char **root, uint32_t *gen) {
#ifdef ESP_PLATFORM
  if (sd_storage_acquire(40, root) != ESP_OK)
    return false;
  *gen = sd_storage_generation();
  return true;
#else
  if (atomic_load(&fail_storage) || !host_root[0])
    return false;
  *root = host_root;
  *gen = atomic_load(&host_generation);
  return true;
#endif
}
static void storage_close(void) {
#ifdef ESP_PLATFORM
  sd_storage_release();
#endif
}
static bool file_read(const char *name, void *data, size_t n,
                      uint32_t expected) {
  const char *root;
  uint32_t gen;
  if (!storage_open(&root, &gen))
    return false;
  bool ok = false;
  errno = 0;
  char path[1280];
  if (gen == expected && snprintf(path, sizeof(path), "%s/maps/%s/%s", root,
                                  pack_dir, name) < (int)sizeof(path)) {
    FILE *f = fopen(path, "rb");
    if (f) {
      ok = sd_asset_read(f, data, n) == n && fgetc(f) == EOF && !ferror(f);
      int error = errno;
      fclose(f);
      if (!ok) last_read_error = error ? error : EIO;
    } else last_read_error = errno ? errno : EIO;
  }
  storage_close();
  return ok;
}
static bool read_tile(void *context, const char *name, void *p, size_t n) {
  (void)context;
  uint64_t t = clock_ms();
  bool ok = file_read(name, p, n, generation);
  unsigned elapsed = clock_ms() - t;
  if (elapsed > read_ms_max)
    read_ms_max = elapsed;
  return ok;
}
static void yield_row(void *context) {
  (void)context; /* One tick per eight rows limits CPU monopolization. */
  static unsigned row;
  if (++row % 8 == 0)
    nap(1);
}
static bool cancelled(void *context) {
  sharp_map_view_t *v = context;
  LOCK();
  bool result = v->closed || v->revision != v->working;
  UNLOCK();
  return result;
}
static bool prepare_catalog(void) {
  const char *root;
  uint32_t gen;
  if (!storage_open(&root, &gen))
    return false;
  char path[1280];
  long length = 0;
  FILE *f = NULL;
  if (editorial_rejected_generation != gen) {
    editorial_rejected = false;
    editorial_rejected_generation = gen;
  }
  char old_dir[40];
  snprintf(old_dir, sizeof(old_dir), "%s", pack_dir);
  snprintf(path, sizeof(path), "%s/maps/sharp-editorial-v1/manifest.json",
           root);
  errno = 0;
  FILE *probe = fopen(path, "rb");
  if (!probe && errno != ENOENT) { last_read_error = errno; storage_close(); return false; }
  if (probe && !editorial_rejected) {
    fclose(probe);
    snprintf(pack_dir, sizeof(pack_dir), "sharp-editorial-v1");
  } else {
    if (probe)
      fclose(probe);
    snprintf(pack_dir, sizeof(pack_dir), "sharp-v1");
  }
  atomic_store(&editorial_pack, !strcmp(pack_dir, "sharp-editorial-v1"));
  bool bounded = snprintf(path, sizeof(path), "%s/maps/%s/manifest.json", root,
                          pack_dir) < (int)sizeof(path);
  if (bounded) {
    errno = 0;
    f = fopen(path, "rb");
    if (!f && errno != ENOENT) { last_read_error = errno; storage_close(); return false; }
    if (f) {
      if (fseek(f, 0, SEEK_END) != 0 || (length = ftell(f)) < 0) {
        last_read_error = errno ? errno : EIO; fclose(f); storage_close(); return false;
      }
      fclose(f);
    }
  }
  storage_close();
  if (length < 100 || length > 400000) {
    if (!strcmp(pack_dir, "sharp-editorial-v1")) {
      editorial_rejected = true;
      atomic_store(&editorial_pack, false);
      return prepare_catalog();
    }
    return false;
  }
  if (catalog_ready && generation == gen && !strcmp(old_dir, pack_dir))
    return true;
  sharp_cache_clear(&cache, release);
  catalog_ready = false;
  generation = gen;
  if (!catalog)
    catalog = pixels_alloc(sizeof(*catalog));
  if (!catalog)
    return false;
  char *text = pixels_alloc((size_t)length + 1);
  if (!text)
    return false;
  bool read_ok = file_read("manifest.json", text, length, gen);
  text[length] = 0;
  errno = 0;
  bool ok = read_ok && sharp_catalog_parse(catalog, text, length);
  if (read_ok && !ok && errno == ENOMEM) last_read_error = ENOMEM;
  release(text);
  cache.catalog = catalog;
  cache.alloc = pixels_alloc;
  cache.read = read_tile;
  cache.yield = yield_row;
  cache.cancelled = cancelled;
  if (read_ok && !ok && last_read_error != ENOMEM &&
      !strcmp(pack_dir, "sharp-editorial-v1")) {
    editorial_rejected = true;
    atomic_store(&editorial_pack, false);
    return prepare_catalog();
  }
  catalog_ready = ok;
  return ok;
}
static void worker_step(void) {
  sharp_map_view_t *v = NULL;
  sharp_viewport_t wanted = {0};
  unsigned revision = 0;
  uint64_t now = clock_ms();
  LOCK();
  for (unsigned i = 0; i < CLIENTS; i++)
    if (clients[i] && clients[i]->dirty && clients[i]->due <= now) {
      v = clients[i];
      atomic_fetch_add(&v->refs, 1);
      wanted = v->desired;
      revision = v->revision;
      v->working = revision;
      v->dirty = false;
      v->busy = true;
      break;
    }
  UNLOCK();
  if (!v) {
    static uint64_t probe_at;
    bool active = false;
    LOCK();
    for (int i = 0; i < CLIENTS; i++)
      if (clients[i] && clients[i]->revision)
        active = true;
    UNLOCK();
    if (active && now >= probe_at) {
      probe_at = now + 5000;
      uint32_t before = generation, seen = 0;
      const char *root;
      bool healthy = storage_open(&root, &seen);
      if (healthy) {
        char path[1280];
        healthy = snprintf(path, sizeof(path), "%s/maps/%s/manifest.json", root,
                           pack_dir) < (int)sizeof(path);
        FILE *f = healthy ? fopen(path, "rb") : NULL;
        healthy = f != NULL;
        if (f)
          fclose(f);
        storage_close();
      }
      if (healthy && seen != generation) {
        generation = seen;
        catalog_ready = false;
        sharp_cache_clear(&cache, release);
      }
      LOCK();
      for (int i = 0; i < CLIENTS; i++)
        if (clients[i] && clients[i]->revision &&
            (!healthy || before != generation) &&
            (clients[i]->failures < 8 || before != generation)) {
          if (before != generation) clients[i]->failures = 0;
          clients[i]->dirty = true;
          clients[i]->due = now + 100;
          snprintf(clients[i]->state, sizeof(clients[i]->state),
                   healthy ? "SD DETAIL LOADING"
                           : "BUILT-IN / SD DETAIL UNAVAILABLE");
        }
      UNLOCK();
    }
    if (!idle_since)
      idle_since = now;
    if (now - idle_since > 30000) {
      sharp_cache_clear(&cache, release);
      release(catalog);
      catalog = NULL;
      cache.catalog = NULL;
      catalog_ready = false;
      idle_since = now;
    }
    return;
  }
  idle_since = 0;
  uint64_t began = clock_ms();
  frame_t *f = NULL;
  const char *error = "BUILT-IN / SD DETAIL UNAVAILABLE";
  last_read_error = 0;
  bool available = prepare_catalog();
  if (v->editorial_world && !atomic_load(&editorial_pack))
    error = "BUILT-IN / SD WORLD PALETTE UPDATE NEEDED";
  if (available && (!v->editorial_world || wanted.map != SHARP_WORLD ||
                    atomic_load(&editorial_pack))) {
    f = frame_new(&wanted, (v->editorial_lakes && wanted.map == SHARP_LAKES) || (v->editorial_world && wanted.map == SHARP_WORLD));
    if (f)
      f->revision = revision;
    if (!f)
      error = "BUILT-IN / MAP MEMORY BUSY";
    else {
      cache.context = v;
      if (!sharp_compose(&cache, &wanted, f->pixels, &f->detail)) {
        frame_drop(f);
        f = NULL;
        error = last_read_error == ENOMEM ? "BUILT-IN / MAP MEMORY BUSY"
                                         : "BUILT-IN / SD TILE UNAVAILABLE";
      }
      if(f && v->editorial_lakes && wanted.map==SHARP_LAKES) {
        /* Presentation-only water fill on private output. Tile cache stays immutable;
         * existing SD pack and canonical Mercator geometry are unchanged. */
        size_t count=(size_t)wanted.width*wanted.height;
        for(size_t i=0;i<count;i++) {
          uint16_t pixel=f->pixels[2*i]|((uint16_t)f->pixels[2*i+1]<<8);
          if(pixel==0x1105 || pixel==0x0988) {f->pixels[2*i]=0x8f;f->pixels[2*i+1]=0x4b;}
        }
      }
      if (f && f->alpha) {
        /* Worker-private output only: leave cached tile buffers and GUI leases
         * immutable. RGB565 cannot represent #101B23 exactly; transparent page
         * pixels avoid a quantized ocean rectangle without rescaling geometry.
         */
        size_t count = (size_t)wanted.width * wanted.height;
        uint8_t *alpha = f->pixels + count * 2;
        for (size_t i = 0; i < count; i++) {
          uint16_t pixel =
              f->pixels[2 * i] | ((uint16_t)f->pixels[2 * i + 1] << 8);
          alpha[i] = pixel == 0x10c4 ? 0 : 255;
        }
      }
    }
  }
  if (!available && last_read_error == ENOMEM)
    error = "BUILT-IN / MAP MEMORY BUSY";
  frame_t *old = NULL;
  LOCK();
  v->busy = false;
  metrics = (sharp_map_metrics_t){cache.pixel_bytes,
                                  atomic_load(&frame_bytes),
                                  atomic_load(&peak_frame_bytes),
                                  cache.reads,
                                  cache.hits,
                                  cache.failures,
                                  read_ms_max,
                                  (unsigned)(clock_ms() - began)};
  if (!v->closed && revision == v->revision) {
    if (f) {
      old = v->published;
      v->published = f;
      f = NULL;
      snprintf(v->state, sizeof(v->state), "SD DETAIL %dx",
               v->published->detail);
    } else {
      v->failures++;
      v->dirty = v->failures < 8;
      v->due = clock_ms() + 5000;
      snprintf(v->state, sizeof(v->state), "%s", error);
    }
  }
  UNLOCK();
#ifdef ESP_PLATFORM
  static uint64_t logged;
  if (clock_ms() - logged > 10000) {
    logged = clock_ms();
    ESP_LOGI("sharp_maps",
             "cache=%u frame=%u peak_frame=%u SD_read_max=%ums frame_ms=%u "
             "internal_free=%u stack_unused=%u",
             (unsigned)metrics.cache_bytes, (unsigned)metrics.frame_bytes,
             (unsigned)metrics.peak_frame_bytes, metrics.max_sd_read_ms,
             metrics.last_frame_ms,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL |
                                               MALLOC_CAP_8BIT),
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
  }
#endif
  frame_drop(old);
  frame_drop(f);
  client_drop(v);
}
#ifdef ESP_PLATFORM
static void worker(void *unused) {
  (void)unused;
  for (;;) {
    worker_step();
    nap(20);
  }
}
#else
static void *worker(void *unused) {
  (void)unused;
  while (!atomic_load(&stop)) {
    worker_step();
    nap(5);
  }
  return NULL;
}
#endif
static bool start_worker(void) {
  if (running)
    return true;
  if (worker_attempts >= 6) return false;
  worker_attempts++;
#ifdef ESP_PLATFORM
  /* File-only worker never writes flash/NVS. Keep its stack in PSRAM just
   * like its frames/catalog, rather than reserving 96 KiB of internal RAM
   * before attempting an 8 KiB task. Task creation remains the real gate. */
  if (xTaskCreateWithCaps(worker, "sharp_maps", 8192, NULL, 1, NULL,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    ESP_LOGW("sharp_maps", "worker allocation failed internal=%u psram=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return false;
  }
#else
  if (!host_root[0]) {
    const char *env = getenv("MC_SHARP_MAP_ROOT");
    if (env)
      snprintf(host_root, sizeof(host_root), "%s", env);
  }
  if (!host_root[0])
    return false;
  atomic_store(&stop, false);
  if (pthread_create(&thread, NULL, worker, NULL))
    return false;
#endif
  running = true;
  return true;
}
bool sharp_map_ready(const sharp_map_view_t *v) {
  return v && v->front && v->front->revision == v->revision;
}
static void fallback_visible(sharp_map_view_t *v, bool visible) {
  if (!v->fallback)
    return;
  if (v->fallback == v->owner)
    lv_obj_set_style_image_opa(v->fallback,
                               visible ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  else if (visible)
    lv_obj_remove_flag(v->fallback, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(v->fallback, LV_OBJ_FLAG_HIDDEN);
}
void sharp_map_fallback(sharp_map_view_t *v, lv_obj_t *image) {
  if (v)
    v->fallback = image;
}
static void poll(lv_timer_t *t) {
  sharp_map_view_t *v = lv_timer_get_user_data(t);
  static uint64_t retry_worker;
  if (!running && worker_attempts < 6 && v->revision && clock_ms() >= retry_worker) {
    retry_worker = clock_ms() + 5000;
    start_worker();
  }
  frame_t *next = NULL;
  char state[80];
  LOCK();
  snprintf(state, sizeof(state), "%s", v->state);
  if (v->published && v->published != v->front) {
    next = v->published;
    atomic_fetch_add(&next->refs, 1);
  }
  UNLOCK();
  if (next) { /* GUI-only descriptor: worker never mutates memory used by LVGL.
               */
    lv_image_cache_drop(&v->image);
    lv_image_header_cache_drop(&v->image);
    frame_t *old = v->front;
    v->front = next;
    v->image = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC,
                   .cf = next->alpha ? LV_COLOR_FORMAT_RGB565A8
                                     : LV_COLOR_FORMAT_RGB565,
                   .w = next->viewport.width,
                   .h = next->viewport.height,
                   .stride = next->viewport.width * 2},
        .data_size = next->viewport.width * next->viewport.height *
                     (next->alpha ? 3 : 2),
        .data = next->pixels};
    frame_drop(old);
    lv_obj_invalidate(v->owner);
  }
  fallback_visible(v, !sharp_map_ready(v));
  if (v->front && strncmp(state, "SD DETAIL", 9))
    snprintf(v->shown, sizeof(v->shown), "RETAINED SD / %.65s",
             strstr(state, " / ") ? strstr(state, " / ") + 3 : state);
  else
    snprintf(v->shown, sizeof(v->shown), "%s", state);
  if (v->label) {
    char caption[128];
    snprintf(caption, sizeof(caption), "%s%s", v->prefix, v->shown);
    if (strcmp(lv_label_get_text(v->label), caption))
      lv_label_set_text(v->label, caption);
  }
}
static void deleted(lv_event_t *e) {
  sharp_map_view_t *v = lv_event_get_user_data(e);
  LOCK();
  v->closed = true;
  for (int i = 0; i < CLIENTS; i++)
    if (clients[i] == v)
      clients[i] = NULL;
  UNLOCK();
  lv_timer_delete(v->timer);
  lv_image_cache_drop(&v->image);
  lv_image_header_cache_drop(&v->image);
  frame_drop(v->front);
  v->front = NULL;
  client_drop(v);
}
static void draw(lv_event_t *e) {
  sharp_map_view_t *v = lv_event_get_user_data(e);
  lv_area_t a;
  lv_obj_get_coords(v->owner, &a);
  sharp_map_draw(v, lv_event_get_layer(e), &a);
}
sharp_map_view_t *sharp_map_attach(lv_obj_t *owner, sharp_map_id_t map,
                                   int width, int height,
                                   lv_event_code_t event) {
  if (!running) worker_attempts = 0;
  if (!owner || map < 0 || map >= 7 || width < 1 || height < 1 || width > 640 ||
      height > 400)
    return NULL;
  sharp_map_view_t *v = pixels_alloc(sizeof(*v));
  if (!v)
    return NULL;
  memset(v, 0, sizeof(*v));
  atomic_init(&v->refs, 1);
  atomic_init(&v->editorial_lakes, false);
  v->owner = owner;
  v->desired = (sharp_viewport_t){map, width, height, 0, 0, 1, 1};
  snprintf(v->state, sizeof(v->state), "BUILT-IN / SD DETAIL PENDING");
  snprintf(v->shown, sizeof(v->shown), "%s", v->state);
  int slot = -1;
  LOCK();
  for (int i = 0; i < CLIENTS; i++)
    if (!clients[i]) {
      slot = i;
      clients[i] = v;
      break;
    }
  UNLOCK();
  if (slot < 0) {
    release(v);
    return NULL;
  }
  v->timer = lv_timer_create(poll, 100, v);
  if (!v->timer) {
    LOCK();
    clients[slot] = NULL;
    UNLOCK();
    release(v);
    return NULL;
  }
  lv_obj_add_event_cb(owner, deleted, LV_EVENT_DELETE, v);
  if (event == LV_EVENT_DRAW_MAIN || event == LV_EVENT_DRAW_POST)
    lv_obj_add_event_cb(owner, draw, event, v);
  return v;
}
void sharp_map_set(sharp_map_view_t *v, double x, double y, double sx,
                   double sy) {
  if (!v || !isfinite(x) || !isfinite(y) || !isfinite(sx) || !isfinite(sy) ||
      sx <= 0 || sy <= 0 || sx > 16 || sy > 16)
    return;
  bool started = start_worker();
  LOCK();
  sharp_viewport_t *p = &v->desired;
  if (!v->revision || p->x != x || p->y != y || p->sx != sx || p->sy != sy) {
    p->x = x;
    p->y = y;
    p->sx = sx;
    p->sy = sy;
    v->revision++;
    v->failures = 0;
    v->dirty = true;
    v->due = clock_ms() + 100;
    snprintf(v->state, sizeof(v->state),
             started ? "SD DETAIL LOADING"
                     : "BUILT-IN / SD WORKER UNAVAILABLE");
  }
  UNLOCK();
  fallback_visible(v, !sharp_map_ready(v));
  lv_obj_invalidate(v->owner);
}
void sharp_map_draw(sharp_map_view_t *v, lv_layer_t *layer,
                    const lv_area_t *a) {
  if (!v || !v->front)
    return;
  sharp_viewport_t *p = &v->front->viewport, *q = &v->desired;
  double sx = q->sx / p->sx, sy = q->sy / p->sy;
  int x = a->x1 + lround(q->x - p->x * sx),
      y = a->y1 + lround(q->y - p->y * sy);
  lv_draw_image_dsc_t d;
  lv_draw_image_dsc_init(&d);
  d.src = &v->image;
  d.pivot = (lv_point_t){0, 0};
  d.scale_x = lround(sx * 256);
  d.scale_y = lround(sy * 256);
  d.antialias = true;
  /* Explicit clipping prevents transformed retained frames spilling into
   * labels. */
  lv_area_t clip = layer->_clip_area,
            viewport = {a->x1, a->y1, a->x1 + q->width - 1,
                        a->y1 + q->height - 1},
            intersection;
  if (!lv_area_intersect(&intersection, &clip, &viewport))
    return;
  layer->_clip_area = intersection;
  lv_area_t image = {x, y, x + p->width - 1, y + p->height - 1};
  lv_draw_image(layer, &d, &image);
  layer->_clip_area = clip;
}
void sharp_map_status_label(sharp_map_view_t *v, lv_obj_t *l) {
  if (!v && l)
    lv_label_set_text(l, "BUILT-IN / SD DETAIL UNAVAILABLE");
  if (v) {
    v->label = l;
    if (l) {
      lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
      lv_obj_set_height(l, 22);
    }
  }
}
void sharp_map_status_prefix(sharp_map_view_t *v, const char *prefix) {
  if (v)
    snprintf(v->prefix, sizeof(v->prefix), "%s", prefix ? prefix : "");
}
void sharp_map_metrics(sharp_map_metrics_t *out) {
  if (!out)
    return;
  LOCK();
  *out = metrics;
  UNLOCK();
  out->frame_bytes = atomic_load(&frame_bytes);
  out->peak_frame_bytes = atomic_load(&peak_frame_bytes);
}
const char *sharp_map_status(sharp_map_view_t *v) {
  return v ? v->shown : "BUILT-IN / MAP MEMORY BUSY";
}
#ifndef ESP_PLATFORM
void sharp_map_host_root(const char *root) {
  if (!running)
    snprintf(host_root, sizeof(host_root), "%s", root ? root : "");
}
void sharp_map_host_stop(void) {
  if (running) {
    atomic_store(&stop, true);
    pthread_join(thread, NULL);
    running = false;
  }
  sharp_cache_clear(&cache, release);
  release(catalog);
  catalog = NULL;
  cache.catalog = NULL;
  catalog_ready = false;
}
void sharp_map_host_remount(void) { atomic_fetch_add(&host_generation, 1); }
void sharp_map_host_fault(bool storage, bool allocation) {
  atomic_store(&fail_storage, storage);
  atomic_store(&fail_alloc, allocation);
}
void sharp_map_host_settle(unsigned ms) {
  uint64_t until = clock_ms() + ms;
  for (int i = 0; i < CLIENTS; i++) {
    LOCK();
    sharp_map_view_t *v = clients[i];
    UNLOCK();
    if (v) {
      uint64_t now = clock_ms();
      if (now < until)
        sharp_map_host_wait(v, (unsigned)(until - now));
    }
  }
}
bool sharp_map_host_wait(sharp_map_view_t *v, unsigned ms) {
  if (!v || !v->revision)
    return true;
  uint64_t until = clock_ms() + ms;
  while (v && clock_ms() < until) {
    poll(v->timer);
    LOCK();
    bool done = !v->dirty && !v->busy && v->front &&
                v->front->revision == v->revision && v->front == v->published;
    UNLOCK();
    if (done)
      return true;
    nap(10);
  }
  return false;
}
#endif

void sharp_map_require_editorial_world(sharp_map_view_t *v) {
  if (!v)
    return;
  LOCK();
  v->editorial_world = true;
  v->revision++;
  v->dirty = true;
  v->due = clock_ms() + 100;
  UNLOCK();
}

void sharp_map_lake_overview_palette(sharp_map_view_t *v) {
  if (!v)
    return;
  LOCK();
  v->editorial_lakes = true;
  v->revision++;
  v->dirty = true;
  v->due = clock_ms() + 100;
  UNLOCK();
}
