#include "sharp_map.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) {
  (void)a;
  (void)p;
  lv_display_flush_ready(d);
}
static void screenshot(lv_obj_t *root, const char *file) {
  lv_draw_buf_t *b = lv_snapshot_take(root, LV_COLOR_FORMAT_ARGB8888);
  assert(b);
  uint8_t *rgba = malloc(1024 * 600 * 4);
  for (int y = 0; y < 600; y++)
    for (int x = 0; x < 1024; x++) {
      uint8_t *s = b->data + y * b->header.stride + x * 4,
              *d = rgba + (y * 1024 + x) * 4;
      d[0] = s[2];
      d[1] = s[1];
      d[2] = s[0];
      d[3] = 255;
    }
  unsigned char *png = NULL;
  size_t n = 0;
  assert(!lodepng_encode32(&png, &n, rgba, 1024, 600));
  FILE *f = fopen(file, "wb");
  assert(f && fwrite(png, 1, n, f) == n);
  fclose(f);
  free(png);
  free(rgba);
  lv_draw_buf_destroy(b);
}
int main(int argc, char **argv) {
  assert(argc == 3 || argc == 4);
  sharp_map_host_root(argv[1]);
  lv_init();
  lv_display_t *d = lv_display_create(1024, 600);
  static uint32_t scan[1024 * 20];
  lv_display_set_buffers(d, scan, NULL, sizeof(scan),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, flush);
  lv_obj_t *screen = lv_screen_active();
  lv_obj_remove_style_all(screen);
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x052233), 0);
  lv_obj_set_style_bg_opa(screen, 255, 0);
  /* Installed software decoder: custom RGB565, no file header, explicit 516
   * stride, little endian; distinct RGB primaries reveal accidental swapping.
   */
  uint8_t *raw = calloc(1, SHARP_TILE_BYTES);
  raw[0] = 0;
  raw[1] = 0xf8;
  raw[(258 + 1) * 2] = 0xe0;
  raw[(258 + 1) * 2 + 1] = 7;
  raw[(256 * 258 + 256) * 2] = 31;
  lv_image_dsc_t source = {.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                      .cf = LV_COLOR_FORMAT_RGB565,
                                      .w = 258,
                                      .h = 258,
                                      .stride = 516},
                           .data_size = SHARP_TILE_BYTES,
                           .data = raw};
  lv_obj_t *img = lv_image_create(screen);
  lv_image_set_src(img, &source);
  lv_obj_set_pos(img, 0, 0);
  lv_obj_update_layout(screen);
  lv_draw_buf_t *b = lv_snapshot_take(screen, LV_COLOR_FORMAT_ARGB8888);
  assert(b);
  assert(b->data[2] == 255 && b->data[1] == 0 && b->data[0] == 0);
  uint8_t *p = b->data + b->header.stride + 4;
  assert(p[1] >= 252 && p[2] == 0 && p[0] == 0);
  p = b->data + 256 * b->header.stride + 256 * 4;
  assert(p[0] == 255 && p[1] == 0 && p[2] == 0);
  lv_draw_buf_destroy(b);
  lv_obj_clean(screen);
  free(raw);
  lv_obj_t *map = lv_obj_create(screen);
  lv_obj_remove_style_all(map);
  lv_obj_set_size(map, 576, 288);
  sharp_map_view_t *v =
      sharp_map_attach(map, SHARP_WORLD, 576, 288, LV_EVENT_DRAW_MAIN);
  assert(v);
  sharp_map_set(v, 0, 0, 1, 1);
  if(argc==4){assert(!strcmp(argv[3],"--expect-fallback"));assert(!sharp_map_host_wait(v,700));assert(strstr(sharp_map_status(v),"BUILT-IN"));lv_obj_delete(map);sharp_map_host_stop();lv_deinit();puts("PASS: malformed/missing SD pack stays on built-in fallback");return 0;}
  assert(sharp_map_host_wait(v, 10000));
  assert(!strcmp(sharp_map_status(v), "SD DETAIL 1x"));
  sharp_map_set(v, -.375, -10.25, 2, 2);
  assert(sharp_map_host_wait(v, 10000));
  assert(!strcmp(sharp_map_status(v), "SD DETAIL 2x"));
  sharp_map_host_fault(true, false);
  sharp_map_set(v, -100, -30, 2, 2);
  assert(!sharp_map_host_wait(v, 500));
  assert(strstr(sharp_map_status(v), "RETAINED SD"));
  char path[1024];
  snprintf(path, sizeof(path), "%s/removal-retained.png", argv[2]);
  screenshot(screen, path);
  sharp_map_host_fault(false, false);
  sharp_map_set(v, -101, -30, 2, 2);
  assert(sharp_map_host_wait(v, 10000));
  sharp_map_host_fault(false, true);
  sharp_map_set(v, -102, -30, 4, 4);
  assert(!sharp_map_host_wait(v, 500));
  assert(strstr(sharp_map_status(v), "RETAINED SD"));
  sharp_map_host_fault(false, false);
  sharp_map_set(v, -103, -30, 4, 4);
  assert(sharp_map_host_wait(v, 10000));
  sharp_map_host_remount();
  sharp_map_set(v, -104, -30, 4, 4);
  assert(sharp_map_host_wait(v, 10000));
  /* Cancel during worker reads/composition, close and reopen, force LRU churn.
   * The next draw uses a leased viewport, never a reclaimed tile allocation. */
  for (unsigned i = 0; i < 40; i++) {
    sharp_map_set(v, -i * 7.25, -i * 2.125,
                  (i % 3 == 0)   ? 1
                  : (i % 3 == 1) ? 2
                                 : 4,
                  (i % 3 == 0)   ? 1
                  : (i % 3 == 1) ? 2
                                 : 4);
    if (i % 4 == 0) {
      lv_obj_delete(map);
      map = lv_obj_create(screen);
      lv_obj_remove_style_all(map);
      lv_obj_set_size(map, 576, 288);
      v = sharp_map_attach(map, SHARP_WORLD, 576, 288, LV_EVENT_DRAW_MAIN);
      assert(v);
      sharp_map_set(v, 0, 0, 1, 1);
    }
    lv_refr_now(d);
  }
  sharp_map_set(v, -100.125, -150.375, 4, 4);
  assert(sharp_map_host_wait(v, 10000));
  lv_obj_t *extra[3];
  sharp_map_view_t *views[2];
  for (int i = 0; i < 3; i++) {
    extra[i] = lv_obj_create(screen);
    lv_obj_remove_style_all(extra[i]);
    lv_obj_set_size(extra[i], 640, 400);
    sharp_map_view_t *next =
        sharp_map_attach(extra[i], i ? SHARP_WELLAND : SHARP_LAKES, 640, 400,
                         LV_EVENT_DRAW_MAIN);
    if (i < 2) {
      assert(next);
      views[i] = next;
      sharp_map_set(next, -200, -100, 4, 4);
    } else
      assert(!next);
  }
  for (int i = 0; i < 2; i++)
    assert(sharp_map_host_wait(views[i], 10000));
  for (int k = 0; k < 12; k++) {
    sharp_map_set(v, -100 - k, -40, 4, 4);
    for (int i = 0; i < 2; i++)
      sharp_map_set(views[i], -200 - k, -100, 4, 4);
    lv_refr_now(d);
  }
  sharp_map_host_settle(12000);
  for (int i = 0; i < 3; i++)
    lv_obj_delete(extra[i]);
  lv_obj_delete(map);
  sharp_map_host_stop();
  sharp_map_metrics_t stats;
  sharp_map_metrics(&stats);
  assert(stats.frame_bytes == 0 && stats.peak_frame_bytes <= 2 * 1024 * 1024 &&
         stats.cache_bytes <= SHARP_CACHE_SLOTS * SHARP_TILE_BYTES);
  printf("Measured host allocation peak: frames=%zu bytes; last cache=%zu "
         "bytes; longest disk read=%u ms\n",
         stats.peak_frame_bytes, stats.cache_bytes, stats.max_sd_read_ms);
  lv_deinit();
  puts("PASS: actual LVGL RGB565 LE/516-byte stride, leased async publication, "
       "retained/recovered storage and allocation failures, rapid viewport "
       "churn and 10 pending-close cycles");
  return 0;
}
