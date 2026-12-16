#include "recovery_art.h"
#include "sd_asset_io.h"
#include "editorial_widgets.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include <stdatomic.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "sd_storage.h"
#define art_alloc(n) heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static SemaphoreHandle_t mutex;
static bool worker_started;
#define lock() xSemaphoreTake(mutex, portMAX_DELAY)
#define unlock() xSemaphoreGive(mutex)
#else
#define art_alloc(n) malloc(n)
#define lock() ((void)0)
#define unlock() ((void)0)
static char host_root[1024];
void recovery_art_host_root(const char *p) {
  snprintf(host_root, sizeof(host_root), "%s", p ? p : "");
}
#endif
#define CLIENTS 5
#define ART_BYTES_MAX (640U * 320U * 4U)
typedef struct {
  atomic_uint refs;
  uint8_t *pixels;
  unsigned w, h;
} frame_t;
typedef enum {
  ART_WAITING, ART_READY, ART_SD_BUSY, ART_SD_UNAVAILABLE, ART_MEMORY,
  ART_READ_ERROR, ART_FILE_MISSING, ART_INVALID, ART_BAD_KEY, ART_EXHAUSTED
} art_status_t;
static const char *status_name(art_status_t status) {
  static const char *const names[] = {"waiting", "ready", "sd_busy", "sd_unavailable",
      "memory", "read_error", "file_missing", "invalid_asset", "invalid_key", "retry_exhausted"};
  return names[status];
}
static bool retryable(art_status_t status) {
  return status == ART_SD_BUSY || status == ART_SD_UNAVAILABLE ||
         status == ART_MEMORY || status == ART_READ_ERROR;
}
static uint64_t monotonic_ms(void) {
#ifdef ESP_PLATFORM
  return (uint64_t)esp_timer_get_time() / 1000;
#else
  return lv_tick_get();
#endif
}
typedef struct {
  art_status_t status;
  int platform_error, io_error;
} load_result_t;
typedef struct {
  bool active, pending, loading;
  unsigned epoch, attempts;
  uint64_t retry_at;
  art_status_t status;
  char key[48];
  frame_t *ready;
} slot_t;
static slot_t slots[CLIENTS];
static atomic_uint decoded_bytes;
uint32_t recovery_art_live_bytes(void) { return atomic_load(&decoded_bytes); }
typedef struct {
  unsigned slot, epoch;
  lv_obj_t *image, *message;
  lv_timer_t *timer;
  frame_t *frame;
  lv_image_dsc_t descriptor;
  int w, h;
} view_t;
static void release(frame_t *f) {
  if (f && atomic_fetch_sub(&f->refs, 1) == 1) {
    if (f->pixels)
      atomic_fetch_sub(&decoded_bytes, f->w * f->h * 4);
    free(f->pixels);
    free(f);
  }
}
static unsigned u32(const uint8_t *p) {
  return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 |
         (unsigned)p[3] << 24;
}
static unsigned crc32(const uint8_t *p,size_t n) {
  static const unsigned table[16]={0x00000000U,0x1db71064U,0x3b6e20c8U,0x26d930acU,0x76dc4190U,0x6b6b51f4U,0x4db26158U,0x5005713cU,0xedb88320U,0xf00f9344U,0xd6d6a3e8U,0xcb61b38cU,0x9b64c2b0U,0x86d3d2d4U,0xa00ae278U,0xbdbdf21cU};
  unsigned c=~0U;while(n--){c^=*p++;c=(c>>4)^table[c&15];c=(c>>4)^table[c&15];}return ~c;
}
static frame_t *load(const char *key, load_result_t *result) {
  char path[1200];
  const char *root;
  *result = (load_result_t){.status = ART_BAD_KEY};
  if (!key || !key[0]) return NULL;
  for (const char *p = key; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' ||
          *p == '-')) return NULL;
#ifdef ESP_PLATFORM
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) < 24 * 1024) {
    result->status = ART_MEMORY;
    return NULL;
  }
  esp_err_t error = sd_storage_acquire(10, &root);
  if (error != ESP_OK) {
    result->platform_error = error;
    result->status = error == ESP_ERR_TIMEOUT ? ART_SD_BUSY :
                     error == ESP_ERR_NO_MEM ? ART_MEMORY : ART_SD_UNAVAILABLE;
    return NULL;
  }
  snprintf(path, sizeof(path), "%s/art/editorial-v2/%s.mca", root, key);
#else
  root = host_root[0] ? host_root : getenv("MC_RECOVERY_ART_ROOT");
  if (!root) { result->status = ART_FILE_MISSING; return NULL; }
  snprintf(path, sizeof(path), "%s/%s.mca", root, key);
#endif
  errno = 0;
  FILE *fp = fopen(path, "rb");
  frame_t *f = NULL;
  bool check_crc = false;
  unsigned payload_bytes = 0, expected_crc = 0;
  if (!fp) {
    result->io_error = errno;
    result->status = errno == ENOENT ? ART_FILE_MISSING :
                     errno == EMFILE || errno == ENFILE ? ART_SD_BUSY : ART_READ_ERROR;
  } else {
    uint8_t head[24];
    result->status = ART_INVALID;
    size_t got = sd_asset_read(fp,head,sizeof(head));
    if(got!=sizeof(head)&&errno==ENOMEM)result->status=ART_MEMORY;
    if (got == sizeof(head) && !memcmp(head, "MCART02\0", 8)) {
      unsigned w = u32(head + 8), h = u32(head + 12), bytes = u32(head + 16);
      if (w && h && w <= 640 && h <= 320 && bytes == w * h * 4 && bytes <= ART_BYTES_MAX) {
        f = calloc(1, sizeof(*f));
        if (f) {
          f->w = w; f->h = h;
          atomic_init(&f->refs, 1);
          f->pixels = art_alloc(bytes);
          if (f->pixels) {
            atomic_fetch_add(&decoded_bytes, bytes);
            got = sd_asset_read(fp, f->pixels, bytes);
            if (got != bytes && errno == ENOMEM) result->status = ART_MEMORY;
            int extra = got == bytes ? fgetc(fp) : EOF;
            if (got == bytes && extra == EOF && !ferror(fp)) {
              check_crc = true;
              payload_bytes = bytes;
              expected_crc = u32(head + 20);
            }
          } else result->status = ART_MEMORY;
        } else result->status = ART_MEMORY;
      }
    }
    if (ferror(fp)) {
      result->status = ART_READ_ERROR;
      result->io_error = errno;
      check_crc = false;
    }
    if (fclose(fp) != 0 && check_crc) {
      result->status = ART_READ_ERROR;
      result->io_error = errno;
      check_crc = false;
    }
  }
#ifdef ESP_PLATFORM
  sd_storage_release();
#endif
  /* Verification uses only private PSRAM; do not hold up logbook/track I/O. */
  if (check_crc)
    result->status = crc32(f->pixels, payload_bytes) == expected_crc ? ART_READY : ART_INVALID;
  if (result->status != ART_READY) { release(f); f = NULL; }
  return f;
}
static void one_job(void) {
  unsigned id = CLIENTS, epoch = 0;
  char key[48];
  uint64_t now = monotonic_ms();
  lock();
  for (unsigned i = 0; i < CLIENTS; i++)
    if (slots[i].active && !slots[i].loading &&
        (slots[i].pending || (retryable(slots[i].status) && now >= slots[i].retry_at))) {
      id = i; epoch = slots[i].epoch;
      strcpy(key, slots[i].key);
      slots[i].pending = false;
      slots[i].loading = true;
      break;
    }
  unlock();
  if (id == CLIENTS) return;
  load_result_t result;
  uint64_t began=monotonic_ms();
  frame_t *next = load(key, &result);
  uint64_t elapsed=monotonic_ms()-began;
#ifndef ESP_PLATFORM
  (void)elapsed;
#endif
#ifdef ESP_PLATFORM
  unsigned attempt = 0, delay = 0;
  bool publish = false;
#endif
  lock();
  if (slots[id].active && slots[id].epoch == epoch) {
    slot_t *slot = &slots[id];
    release(slot->ready);
    slot->ready = next;
    slot->status = result.status;
    slot->loading = false;
    if (slot->attempts < 8) slot->attempts++;
    if (slot->attempts >= 8 && retryable(slot->status))
      slot->status = ART_EXHAUSTED;
    unsigned retry_delay = 1000U << LV_MIN(slot->attempts - 1, 4U);
    if (retry_delay > 15000) retry_delay = 15000;
    slot->retry_at = monotonic_ms() + retry_delay;
#ifdef ESP_PLATFORM
    publish = true; attempt = slot->attempts;
    delay = retryable(slot->status) ? retry_delay : 0;
#endif
    next = NULL;
  }
  unlock();
  release(next);
#ifdef ESP_PLATFORM
  if (publish) {
    if (result.status == ART_READY)
      ESP_LOGI("editorial_art", "loaded key=%s attempt=%u live_bytes=%lu elapsed_ms=%llu", key,
               attempt, (unsigned long)recovery_art_live_bytes(),(unsigned long long)elapsed);
    else
      ESP_LOGW("editorial_art", "key=%s result=%s attempt=%u retry_ms=%u err=%d errno=%d dma_free=%u psram_largest=%u",
               key, status_name(result.status), attempt, delay,
               result.platform_error, result.io_error,
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA),
               (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
#endif
}
#ifdef ESP_PLATFORM
static void work(void *unused) {
  (void)unused;
  for (;;) {
    one_job();
    vTaskDelay(pdMS_TO_TICKS(120));
  }
}
#endif
static void poll(lv_timer_t *timer) {
  view_t *v = lv_timer_get_user_data(timer);
  frame_t *f = NULL;
  bool waiting = false;
  art_status_t status = ART_WAITING;
  lock();
  if (slots[v->slot].active && slots[v->slot].epoch == v->epoch) {
    waiting = slots[v->slot].pending || slots[v->slot].loading;
    status = slots[v->slot].status;
    f = slots[v->slot].ready;
    if (f)
      atomic_fetch_add(&f->refs, 1);
  }
  unlock();
  if (!f) {
    const char *message = waiting ? "Loading illustration…"
        : status == ART_SD_BUSY ? "Illustration queued · SD busy"
        : status == ART_MEMORY ? "Illustration queued · Memory busy"
        : status == ART_SD_UNAVAILABLE ? "Illustration retrying · SD unavailable"
        : status == ART_READ_ERROR ? "Illustration retrying · SD read"
        : status == ART_EXHAUSTED ? "Illustration unavailable · Resources; reopen to retry"
        : status == ART_FILE_MISSING ? "Illustration unavailable · File missing"
        : "Illustration unavailable · Asset invalid";
    if (strcmp(lv_label_get_text(v->message), message))
      lv_label_set_text(v->message, message);
  }
  if (!f || f == v->frame) {
    release(f);
    return;
  }
  lv_image_cache_drop(&v->descriptor);
  lv_image_header_cache_drop(&v->descriptor);
  release(v->frame);
  v->frame = f;
  v->descriptor = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                              .cf = LV_COLOR_FORMAT_ARGB8888,
                                              .w = f->w,
                                              .h = f->h,
                                              .stride = f->w * 4},
                                   .data_size = f->w * f->h * 4,
                                   .data = f->pixels};
  lv_image_set_src(v->image, &v->descriptor);
  /* Small legacy family masters stay crisp at their native resolution. */
  unsigned scale = LV_MIN(256U, LV_MIN(v->w * 256 / f->w, v->h * 256 / f->h));
  lv_image_set_pivot(v->image, 0, 0);
  lv_image_set_scale(v->image, scale);
  lv_obj_set_pos(v->image, (v->w - (int)f->w * scale / 256) / 2,
                 (v->h - (int)f->h * scale / 256) / 2);
  lv_obj_add_flag(v->message, LV_OBJ_FLAG_HIDDEN);
}
static void deleted(lv_event_t *e) {
  view_t *v = lv_event_get_user_data(e);
  lv_timer_delete(v->timer);
  lock();
  slot_t *s = &slots[v->slot];
  if (s->epoch == v->epoch) {
    s->active = s->pending = s->loading = false;
    s->epoch++;
    release(s->ready);
    s->ready = NULL;
  }
  unlock();
  lv_image_cache_drop(&v->descriptor);
  lv_image_header_cache_drop(&v->descriptor);
  release(v->frame);
  lv_free(v);
}
lv_obj_t *recovery_art_place(lv_obj_t *p, const char *key, int x, int y, int w,
                             int h) {
  lv_obj_t *root = ed_box(p, x, y, w, h);
#ifdef ESP_PLATFORM
  if (!mutex)
    mutex = xSemaphoreCreateMutex();
  if (!mutex) {
    ed_text(root, "Artwork waiting for memory", UI_TYPE_SMALL, UI_MUTED, 0,
            h / 2, w, 30);
    return root;
  }
  if (!worker_started) {
    worker_started =
        xTaskCreateWithCaps(work, "editorial_art", 4096, NULL, 1, NULL,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
  }
  if (!worker_started) {
    ed_text(root, "Illustration unavailable · worker memory", UI_TYPE_SMALL,
            UI_MUTED, 0, h / 2, w, 30);
    return root;
  }
#endif
  unsigned id = CLIENTS;
  lock();
  for (unsigned i = 0; i < CLIENTS; i++)
    if (!slots[i].active) {
      id = i;
      break;
    }
  unlock();
  if (id == CLIENTS)
    return root;
  view_t *v = lv_malloc_zeroed(sizeof(*v));
  if (!v)
    return root;
  v->slot = id;
  v->w = w;
  v->h = h;
  v->image = lv_image_create(root);
  lv_obj_clear_flag(v->image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  v->message = ed_text(root, "Loading illustration…", UI_TYPE_SMALL, UI_MUTED,
                       0, h / 2 - 10, w, 35);
  ed_center(v->message);
  lock();
  slot_t *s = &slots[id];
  s->epoch++;
  v->epoch = s->epoch;
  s->active = s->pending = true;
  s->loading = false;
  s->status = ART_WAITING;
  s->attempts = 0;
  s->retry_at = 0;
  snprintf(s->key, sizeof(s->key), "%s", key);
  unlock();
  v->timer = lv_timer_create(poll, 200, v);
  if (!v->timer) {
    lock();
    s->active = s->pending = s->loading = false;
    s->epoch++;
    frame_t *ready = s->ready;
    s->ready = NULL;
    unlock();
    release(ready);
    lv_label_set_text(v->message, "Illustration unavailable · timer memory");
    lv_free(v);
    return root;
  }
  lv_obj_add_event_cb(root, deleted, LV_EVENT_DELETE, v);
#ifndef ESP_PLATFORM
  one_job();
  poll(v->timer);
#endif
  return root;
}
