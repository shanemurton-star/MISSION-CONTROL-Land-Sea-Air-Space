#include "ham_overview.h"
#include "mission_home.h"
#include "src/libs/lodepng/lodepng.h"
#include "ui_icons.h"
#include "ui_navigation.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static nav_id_t navigation_current = NAV_HOME;
static lv_obj_t *navigation_drawer;
static unsigned calls, off_calls, on_calls, drawer_opens, drawer_closes;
static nav_id_t called;
static bool reported_open, reopen_in_route;
static void show_main_menu(lv_event_t *event);
static lv_indev_t *touch;
static lv_point_t pointer;
static bool pointer_down;
static void navigation_open(nav_id_t id);
static void stability_diagnostics_set_drawer(bool open) {
  reported_open = open;
  if (open)
    drawer_opens++;
  else
    drawer_closes++;
}
static lv_indev_t *bsp_display_get_input_dev(void) { return touch; }
static int bsp_display_backlight_off(void) {
  off_calls++;
  return 0;
}
static int bsp_display_backlight_on(void) {
  on_calls++;
  return 0;
}
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) assert((x) == 0)
static void route(nav_id_t id) {
  assert(!navigation_drawer && !reported_open);
  assert(!lv_obj_get_child_count(lv_layer_top()));
  called = id;
  calls++;
  if (id != NAV_GRID && id != NAV_SETTINGS)
    navigation_current = id;
  if (reopen_in_route)
    show_main_menu(NULL);
}
#define PAGE(fn, id)                                                           \
  static void fn(lv_event_t *e) {                                              \
    (void)e;                                                                   \
    route(id);                                                                 \
  }
PAGE(create_mission_dashboard, NAV_HOME)
PAGE(create_dashboard, NAV_WEATHER)
PAGE(create_maritime_dashboard, NAV_MARITIME)
PAGE(create_aircraft_dashboard, NAV_AIRCRAFT)
PAGE(create_aircraft_favorites_page, NAV_FLEET)
PAGE(create_satellite_dashboard, NAV_SATELLITES)
PAGE(create_ham_dashboard, NAV_RF)
PAGE(create_system_health_screen, NAV_HEALTH)
PAGE(create_solar_dashboard, NAV_SOLAR)
PAGE(create_radio_spots_dashboard, NAV_BANDS)
PAGE(create_signal_reach_dashboard, NAV_REACH)
PAGE(create_spotting_dashboard, NAV_SPOTTING)
PAGE(create_aprs_dashboard, NAV_APRS)
PAGE(create_pota_dashboard, NAV_PARKS)
PAGE(create_my_pota_dashboard, NAV_MY_POTA)
PAGE(create_logbook_dashboard, NAV_LOGBOOK)
PAGE(create_contact_lookup_placeholder, NAV_CONTACT)
PAGE(show_opportunity_inbox, NAV_GRID)
#define SET_WIFI 0
static void settings_open(int id) {
  assert(id == SET_WIFI);
  route(NAV_SETTINGS);
}
#include "navigation_controller.inc"

static const struct {
  nav_id_t id;
  const char *name;
  int col, row;
} expected[] = {{NAV_HOME, "Mission Control", 0, 0},
                {NAV_WEATHER, "Weather", 0, 1},
                {NAV_MARITIME, "Maritime", 0, 2},
                {NAV_AIRCRAFT, "Aircraft", 0, 3},
                {NAV_FLEET, "Fleet Watch", 0, 4},
                {NAV_SATELLITES, "Satellites", 0, 5},
                {NAV_HEALTH, "System Health", 0, 6},
                {NAV_RF, "RF Operations", 1, 0},
                {NAV_SOLAR, "Solar Conditions", 1, 1},
                {NAV_BANDS, "Band Activity", 1, 2},
                {NAV_REACH, "Signal Reach", 1, 3},
                {NAV_SPOTTING, "Spotting", 1, 4},
                {NAV_APRS, "APRS", 1, 5},
                {NAV_PARKS, "Parks on the Air", 2, 0},
                {NAV_MY_POTA, "My POTA", 2, 1},
                {NAV_LOGBOOK, "Station Logbook", 2, 2},
                {NAV_CONTACT, "Contact Lookup", 2, 3},
                {NAV_GRID, "Ham Alerts", 2, 4},
                {NAV_SETTINGS, "Settings", -1, 0},
                {NAV_SLEEP, "Screen Off", -1, 1}};
static uint32_t framebuffer[1024 * 600];
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) {
  int w = lv_display_get_horizontal_resolution(d);
  for (int y = a->y1; y <= a->y2; y++)
    memcpy(framebuffer + y * w + a->x1,
           p + (y - a->y1) * (a->x2 - a->x1 + 1) * 4, (a->x2 - a->x1 + 1) * 4);
  lv_display_flush_ready(d);
}
static lv_obj_t *named(lv_obj_t *o, const char *name) {
  const char *n = lv_obj_get_user_data(o);
  if (n && !strcmp(n, name))
    return o;
  for (unsigned i = 0; i < lv_obj_get_child_count(o); i++) {
    lv_obj_t *found = named(lv_obj_get_child(o, i), name);
    if (found)
      return found;
  }
  return NULL;
}
static unsigned named_count(lv_obj_t *o, const char *name) {
  unsigned n = 0;
  const char *s = lv_obj_get_user_data(o);
  if (s && !strcmp(s, name))
    n++;
  for (unsigned i = 0; i < lv_obj_get_child_count(o); i++)
    n += named_count(lv_obj_get_child(o, i), name);
  return n;
}
static unsigned object_count(lv_obj_t *o) {
  unsigned n = 1;
  for (unsigned i = 0; i < lv_obj_get_child_count(o); i++)
    n += object_count(lv_obj_get_child(o, i));
  return n;
}
static void screenshot(const char *dir, const char *name) {
  lv_obj_update_layout(lv_layer_top());
  lv_obj_invalidate(lv_screen_active());
  lv_obj_invalidate(lv_layer_top());
  lv_refr_now(lv_display_get_default());
  unsigned char *rgba = malloc(sizeof(framebuffer));
  assert(rgba);
  unsigned bright = 0;
  for (int y = 12; y < 60; y++)
    for (int x = 952; x < 1000; x++) {
      uint32_t c = framebuffer[y * 1024 + x];
      if ((c & 255) > 100 && ((c >> 8) & 255) > 100 && ((c >> 16) & 255) > 100)
        bright++;
    }
  assert(bright > 100);
  const int footer_x[] = {24, 770};
  for (unsigned k = 0; k < 2; k++) {
    unsigned pixels = 0;
    for (int y = 544; y < 592; y++)
      for (int x = footer_x[k]; x < footer_x[k] + 48; x++) {
        uint32_t c = framebuffer[y * 1024 + x];
        if ((c & 255) > 100 && ((c >> 8) & 255) > 100 &&
            ((c >> 16) & 255) > 100)
          pixels++;
      }
    assert(pixels > 80);
  }
  for (unsigned i = 0; i < 1024 * 600; i++) {
    uint8_t *s = (uint8_t *)(framebuffer + i), *d = rgba + i * 4;
    d[0] = s[2];
    d[1] = s[1];
    d[2] = s[0];
    d[3] = 255;
  }
  unsigned char *png;
  size_t size;
  assert(!lodepng_encode32(&png, &size, rgba, 1024, 600));
  char path[600];
  snprintf(path, sizeof(path), "%s/%s.png", dir, name);
  FILE *f = fopen(path, "wb");
  assert(f);
  assert(fwrite(png, 1, size, f) == size);
  fclose(f);
  free(png);
  free(rgba);
}
static void read_pointer(lv_indev_t *in, lv_indev_data_t *data) {
  (void)in;
  data->point = pointer;
  data->state = pointer_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void input(int x, int y, bool down) {
  pointer = (lv_point_t){x, y};
  pointer_down = down;
  lv_obj_update_layout(lv_layer_top());
  lv_tick_inc(25);
  lv_indev_read(touch);
}
static void tap(lv_obj_t *o, bool left_edge) {
  lv_area_t a;
  lv_obj_update_layout(lv_layer_top());
  lv_obj_get_coords(o, &a);
  int x = left_edge ? a.x1 + 4 : (a.x1 + a.x2) / 2, y = (a.y1 + a.y2) / 2;
  input(x, y, true);
  input(x, y, false);
}
static void check_tree(lv_obj_t *o) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE))
    fprintf(stderr, "Scrollable object %s class=%s\n",
            (const char *)lv_obj_get_user_data(o)
                ? (const char *)lv_obj_get_user_data(o)
                : "child",
            lv_obj_check_type(o, &lv_label_class) ? lv_label_get_text(o)
                                                  : "other");
  assert(!lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE));
  if (lv_obj_get_scroll_bottom(o) > 0 || lv_obj_get_scroll_right(o) > 0)
    fprintf(stderr, "Overflow %s: bottom %d right %d\n",
            (const char *)lv_obj_get_user_data(o)
                ? (const char *)lv_obj_get_user_data(o)
                : "child",
            lv_obj_get_scroll_bottom(o), lv_obj_get_scroll_right(o));
  assert(lv_obj_get_scroll_y(o) == 0 && lv_obj_get_scroll_x(o) == 0 &&
         lv_obj_get_scroll_bottom(o) <= 0 && lv_obj_get_scroll_right(o) <= 0);
  if (lv_obj_check_type(o, &lv_label_class)) {
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(o),
                     lv_obj_get_style_text_font(o, 0), 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    assert(!strchr(lv_label_get_text(o), '\n'));
    assert(size.x <= lv_obj_get_width(o));
    assert(size.y <= lv_obj_get_height(o));
  }
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  assert(a.x1 >= 0 && a.x2 < 1024 && a.y1 >= 0 && a.y2 < 600);
  for (unsigned i = 0; i < lv_obj_get_child_count(o); i++)
    check_tree(lv_obj_get_child(o, i));
}
static void verify_layout(nav_id_t active) {
  lv_obj_update_layout(lv_layer_top());
  assert(navigation_drawer && reported_open);
  lv_obj_t *panel = named(navigation_drawer, "Navigation panel");
  assert(lv_obj_get_width(panel) == 1000);
  assert(lv_obj_get_style_border_width(panel, 0) == 0);
  check_tree(navigation_drawer);
  unsigned selected = 0;
  for (unsigned i = 0; i < 20; i++) {
    assert(named_count(navigation_drawer, expected[i].name) == 1);
    lv_obj_t *o = named(navigation_drawer, expected[i].name);
    assert(lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE));
    assert(lv_obj_get_height(o) >= 44);
    bool checked = lv_obj_has_state(o, LV_STATE_CHECKED);
    if (checked)
      selected++;
    assert(checked == (expected[i].id == active && i < 18));
    if (i < 18) {
      assert(lv_obj_get_x(o) == 24 + expected[i].col * 331);
      assert(lv_obj_get_y(o) == 120 + expected[i].row * 52);
      assert(lv_obj_get_width(o) == 310);
    }
  }
  assert(selected == (active == NAV_SETTINGS || active == NAV_SLEEP ? 0 : 1));
  assert(named_count(navigation_drawer, "RF Operations") == 1);
}
static void noaction(lv_event_t *e) { (void)e; }
static void underlying(bool radio) {
  ham_overview_reset();
  lv_obj_clean(lv_screen_active());
  ui_theme_page(lv_screen_active());
  if (radio) {
    lv_event_cb_t actions[HAM_TILE_COUNT];
    for (unsigned i = 0; i < HAM_TILE_COUNT; i++)
      actions[i] = noaction;
    ham_overview_create(actions, "K1TEST", "EN82FS", show_ham_menu, noaction);
  } else {
    lv_event_cb_t actions[MISSION_TILE_COUNT];
    for (unsigned i = 0; i < MISSION_TILE_COUNT; i++)
      actions[i] = noaction;
    mission_overview_create(actions, "K1TEST", "EN82FS", show_main_menu,
                            noaction);
  }
  ham_overview_clock("14:27:35", "Nov 27 2026", "19:27:35", "Nov 27 2026");
}
int main(int argc, char **argv) {
  assert(argc == 2);
  lv_init();
  lv_display_t *d = lv_display_create(1024, 600);
  static uint32_t pixels[1024 * 40];
  lv_display_set_buffers(d, pixels, NULL, sizeof(pixels),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, flush);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_XRGB8888);
  touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, read_pointer);
  const lv_event_cb_t menus[] = {show_main_menu, show_ham_menu,
                                 show_maritime_menu};
  for (unsigned i = 0; i < 2; i++) {
    underlying(i);
    navigation_current = i ? NAV_RF : NAV_HOME;
    menus[i](NULL);
    verify_layout(navigation_current);
    screenshot(argv[1], i ? "navigation-rf" : "navigation-main");
    tap(named(navigation_drawer, "Close navigation"), false);
    assert(!navigation_drawer && !reported_open);
  }
  underlying(true);
  navigation_current = NAV_SPOTTING;
  show_ham_menu(NULL);
  verify_layout(NAV_SPOTTING);
  screenshot(argv[1], "navigation-spotting");
  lv_obj_clean(lv_layer_top());
  assert(!navigation_drawer && !reported_open);
  for (unsigned cycle = 0; cycle < 3; cycle++)
    for (unsigned i = 0; i < 20; i++) {
      navigation_current = i < 18 ? expected[i].id : NAV_HOME;
      lv_tick_inc(500);
      assert(ui_heavy_refresh_allowed());
      menus[cycle](NULL);
      verify_layout(navigation_current);
      unsigned objects = object_count(lv_layer_top());
      menus[(cycle + 1) % 3](NULL);
      assert(object_count(lv_layer_top()) == objects);
      lv_tick_inc(30000);
      assert(!ui_heavy_refresh_allowed());
      unsigned before = calls, was_off = off_calls;
      tap(named(navigation_drawer, expected[i].name), cycle % 2 == 0);
      assert(!navigation_drawer && !reported_open);
      if (expected[i].id == NAV_SLEEP) {
        assert(off_calls == was_off + 1);
        assert(lv_obj_get_child_count(lv_layer_top()) == 1);
        lv_obj_t *wake = lv_obj_get_child(lv_layer_top(), 0);
        tap(wake, false);
        lv_tick_inc(5);
        lv_timer_handler();
        assert(!lv_obj_get_child_count(lv_layer_top()));
        assert(on_calls == off_calls);
      } else {
        assert(calls == before + 1 && called == expected[i].id);
        assert(!lv_obj_get_child_count(lv_layer_top()));
      }
    }
  // Outside vs blank drawer/header, refresh gating and direct screen cleanup.
  for (unsigned i = 0; i < 30; i++) {
    navigation_current = NAV_HOME;
    show_main_menu(NULL);
    unsigned before = calls;
    input(700, 90, true);
    input(700, 90, false);
    assert(navigation_drawer); /* blank inside must not dismiss */
    if (i % 3 == 0) {
      input(1012, 300, true);
      input(1012, 300, false);
    } else if (i % 3 == 1)
      tap(named(navigation_drawer, "Close navigation"), false);
    else
      lv_obj_clean(lv_layer_top());
    if (navigation_drawer || reported_open || calls != before)
      fprintf(stderr,
              "Dismiss cycle %u drawer=%p reported=%u calls=%u before=%u\n", i,
              (void *)navigation_drawer, reported_open, calls, before);
    assert(!navigation_drawer && !reported_open && calls == before);
    lv_tick_inc(500);
    assert(ui_heavy_refresh_allowed());
  }
  // Rapid selection/reentrant page code cannot reuse a stale drawer callback.
  navigation_current = NAV_HOME;
  show_main_menu(NULL);
  unsigned before_reopen = calls;
  reopen_in_route = true;
  tap(named(navigation_drawer, "Weather"), false);
  assert(calls == before_reopen + 1 && navigation_drawer && reported_open);
  verify_layout(NAV_WEATHER);
  reopen_in_route = false;
  tap(named(navigation_drawer, "Fleet Watch"), true);
  assert(calls == before_reopen + 2 && called == NAV_FLEET &&
         !navigation_drawer);
  show_main_menu(NULL);
  lv_obj_t *gear = named(navigation_drawer, "Settings");
  assert(lv_obj_get_style_bg_opa(gear, 0) == LV_OPA_TRANSP);
  lv_obj_add_state(gear, LV_STATE_FOCUSED);
  assert(lv_obj_get_style_outline_width(gear, 0) == 2);
  lv_obj_remove_state(gear, LV_STATE_FOCUSED);
  lv_obj_add_state(gear, LV_STATE_PRESSED);
  assert(lv_obj_get_style_bg_opa(gear, 0) == LV_OPA_COVER);
  lv_obj_clean(lv_layer_top());
  // Nested pages preserve their existing stable parent id through close/reopen.
  navigation_current = NAV_AIRCRAFT;
  show_main_menu(NULL);
  verify_layout(NAV_AIRCRAFT);
  tap(named(navigation_drawer, "Close navigation"), false);
  assert(navigation_current == NAV_AIRCRAFT);
  // Explicit fallback retains every destination rather than clipping narrow
  // displays.
  ham_overview_reset();
  lv_obj_clean(lv_screen_active());
  lv_display_set_resolution(d, 800, 480);
  show_main_menu(NULL);
  lv_obj_update_layout(lv_layer_top());
  lv_obj_t *list = named(navigation_drawer, "Navigation compact route list");
  assert(list && lv_obj_has_flag(list, LV_OBJ_FLAG_SCROLLABLE));
  for (unsigned i = 0; i < 20; i++)
    assert(named_count(navigation_drawer, expected[i].name) == 1);
  lv_obj_scroll_to_view(named(navigation_drawer, "Ham Alerts"), LV_ANIM_OFF);
  unsigned before_fallback=calls;tap(named(navigation_drawer,"Ham Alerts"),false);assert(!navigation_drawer&&called==NAV_GRID&&calls==before_fallback+1);show_main_menu(NULL);tap(named(navigation_drawer,"Settings"),false);assert(!navigation_drawer&&called==NAV_SETTINGS&&calls==before_fallback+2);
  lv_obj_clean(lv_layer_top());
  assert(!navigation_drawer);
  lv_display_set_resolution(d, 1024, 600);
  assert(drawer_opens == drawer_closes);
  lv_deinit();
  puts("Navigation PASS: native 18+2 routes, exact grouping, single-line "
       "bounds, current ids, full-row pointer taps, real dispatch switch, "
       "null-event sleep/wake, outside/close, duplicate-open, refresh gating, "
       "repeated teardown and explicit narrow fallback");
}
