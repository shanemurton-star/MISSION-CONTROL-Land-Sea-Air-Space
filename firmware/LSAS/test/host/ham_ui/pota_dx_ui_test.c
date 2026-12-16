#include "pota_dx_panel.h"
#include "pota_dx_service.h"
#include "src/libs/lodepng/lodepng.h"
#include "ui_theme.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static pd_query_t requested;
static unsigned requests;
void pota_dx_request(const pd_query_t *q, bool refresh) {
  (void)refresh;
  requested = *q;
  requests++;
}
bool pota_dx_copy(pd_view_t *v) {
  (void)v;
  return false;
}
bool pota_dx_retry_due(const pd_view_t *v) {
  (void)v;
  return false;
}
static void noop(lv_event_t *e) { (void)e; }
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) {
  (void)a;
  (void)p;
  lv_display_flush_ready(d);
}
static lv_obj_t *find(lv_obj_t *p, const char *s) {
  if (lv_obj_check_type(p, &lv_label_class) && !strcmp(lv_label_get_text(p), s))
    return p;
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++) {
    lv_obj_t *r = find(lv_obj_get_child(p, i), s);
    if (r)
      return r;
  }
  return NULL;
}
static lv_obj_t *klass(lv_obj_t *p, const lv_obj_class_t *k) {
  if (lv_obj_check_type(p, k))
    return p;
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++) {
    lv_obj_t *r = klass(lv_obj_get_child(p, i), k);
    if (r)
      return r;
  }
  return NULL;
}
static void bounds(lv_obj_t *p) {
  if (lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN))
    return;
  lv_area_t a;
  lv_obj_get_coords(p, &a);
  assert(a.x1 >= 0 && a.y1 >= 0 && a.x2 < 1024 && a.y2 < 600);
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++)
    bounds(lv_obj_get_child(p, i));
}
static void shot(const char *dir, const char *name) {
  lv_obj_update_layout(lv_layer_top());
  bounds(lv_layer_top());
  lv_draw_buf_t *b = lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_ARGB8888);
  assert(b);
  unsigned char *rgba = malloc(1024 * 600 * 4);
  for (unsigned y = 0; y < 600; y++)
    for (unsigned x = 0; x < 1024; x++) {
      const uint8_t *p = b->data + y * b->header.stride + x * 4;
      unsigned char *q = rgba + (y * 1024 + x) * 4;
      q[0] = p[2];
      q[1] = p[1];
      q[2] = p[0];
      q[3] = 255;
    }
  unsigned char *png;
  size_t n;
  assert(!lodepng_encode32(&png, &n, rgba, 1024, 600));
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.png", dir, name);
  FILE *f = fopen(path, "wb");
  assert(f);
  assert(fwrite(png, 1, n, f) == n);
  fclose(f);
  free(png);
  free(rgba);
  lv_draw_buf_destroy(b);
}
static void click(const char *s) {
  lv_obj_t *l = find(lv_layer_top(), s);
  assert(l);
  lv_obj_send_event(lv_obj_get_parent(l), LV_EVENT_SHORT_CLICKED, NULL);
}
int main(int argc, char **argv) {
  assert(argc == 2);
  lv_init();
  lv_display_t *d = lv_display_create(1024, 600);
  static uint8_t buffer[1024 * 24 * 4];
  lv_display_set_buffers(d, buffer, NULL, sizeof(buffer),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, flush);
  ui_theme_install(d);
  lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_SCROLLABLE);
  pd_query_t q = {.role = PH_HUNTED};
  strcpy(q.station, "KF8EFV");
  pd_view_t v = {.loaded = true,
                 .entities = 5,
                 .parks = 35,
                 .qsos = 80,
                 .matched = 5,
                 .rows = 5,
                 .updated = 1795608000};
  strcpy(v.station, q.station);
  strcpy(v.selected, "United States");
  const char *names[] = {"United States", "Canada", "England", "Japan",
                         "New Zealand"};
  for (unsigned i = 0; i < 5; i++) {
    snprintf(v.entity[i].name, 80, "%s", names[i]);
    v.entity[i].parks = 9 - i;
    v.entity[i].qsos = 24 - i * 4;
  }
  v.selection = v.entity[0];
  snprintf(v.message, sizeof(v.message),
           "TEST FIXTURE / official totals and partial QRZ-linked records; not "
           "live personal data");
  v.contacts.available = true;
  v.contacts.total = 9;
  v.contacts.rows = 5;
  for (unsigned i = 0; i < 5; i++) {
    ph_linked_contact_t *r = &v.contacts.row[i];
    snprintf(r->qso.call, 20, i ? "W1AA%u" : "W1AAA", i);
    snprintf(r->park, 20, "US-%04u", i + 1);
    r->park_count = i ? 1 : 2;
    r->qso.date = 20261120;
    r->qso.time = 13700 + i * 100;
    r->qso.minute_precision = true;
    strcpy(r->qso.band, i % 2 ? "40m" : "20m");
    strcpy(r->qso.mode, i % 2 ? "CW" : "FT8");
    strcpy(r->qso.sent, "-08");
    strcpy(r->qso.received, "-12");
  }
  pota_dx_panel_show(&q, &v, noop);
  shot(argv[1], "hunter-entities");
  click("W1AAA");
  assert(find(lv_layer_top(), "2026-11-20   01:37 UTC"));
  shot(argv[1], "linked-qso-detail");
  click("Close");
  click("?");
  shot(argv[1], "source-help");
  click("Close");
  lv_obj_t *search = klass(lv_layer_top(), &lv_textarea_class);
  assert(search);
  lv_obj_send_event(search, LV_EVENT_CLICKED, NULL);
  lv_obj_t *k = klass(lv_layer_top(), &lv_keyboard_class);
  assert(k && !lv_obj_has_flag(k, LV_OBJ_FLAG_HIDDEN));
  shot(argv[1], "entity-search-keyboard");
  lv_textarea_set_text(search, "Canada");
  lv_tick_inc(800);
  lv_timer_handler();
  v.busy = true;
  pota_dx_panel_show(&q, &v, noop);
  click("W1AAA");
  assert(find(lv_layer_top(), "2026-11-20   01:37 UTC"));
  click("Close");
  v.busy = false;
  v.failed = v.stale = true;
  strcpy(v.message,
         "POTA summary unavailable (ESP_ERR_TIMEOUT); saved data retained");
  pota_dx_panel_show(&q, &v, noop);
  shot(argv[1], "retained-error");
  q.role = PH_ACTIVATED;
  v.role = PH_ACTIVATED;
  v.failed = v.stale = false;
  v.entities = v.rows = v.matched = 1;
  v.parks = 1;
  v.qsos = 11;
  v.entity[0].parks = 1;
  v.entity[0].qsos = 11;
  memset(&v.contacts, 0, sizeof(v.contacts));
  strcpy(v.message, "TEST FIXTURE / official completed activation summary; no "
                    "linked contacts loaded");
  pota_dx_panel_show(&q, &v, noop);
  shot(argv[1], "activator-no-linked-qsos");
  for (unsigned i = 0; i < 20; i++) {
    pota_dx_panel_show(&q, &v, noop);
    lv_obj_update_layout(lv_layer_top());
    lv_obj_t *root=lv_obj_get_child(lv_layer_top(),0),*close=NULL;for(unsigned j=0;j<lv_obj_get_child_count(root);j++){lv_obj_t *c=lv_obj_get_child(root,j);if(lv_obj_get_x(c)==962&&lv_obj_check_type(c,&lv_button_class))close=c;}assert(close);lv_obj_send_event(close,LV_EVENT_SHORT_CLICKED,NULL);
  }
  assert(!find(lv_layer_top(), "ACTIVATOR DX"));
  puts("PASS: native 1024x600 entity/contact/detail/error states, source help, "
       "search keyboard, exact UTC and repeated lifecycle");
  lv_deinit();
  return 0;
}
