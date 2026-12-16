#include "ui_navigation.h"
#include "editorial_widget_fonts.h"
#include "editorial_widgets.h"
#include "ui_icons.h"
#include <stdint.h>

/* Only the drawer owns these references. Page preparation may delete the top
 * layer; the delete hook also handles that path without retaining callbacks. */
static lv_obj_t *scrim;
static void (*dispatch)(nav_id_t);

typedef struct {
  nav_id_t id;
  const char *name;
  const char *label;
  ui_icon_kind_t icon;
} destination_t;
static const destination_t main_routes[] = {
    {NAV_HOME, "Mission Control", "MISSION CONTROL", UI_ICON_HOME},
    {NAV_WEATHER, "Weather", "WEATHER", UI_ICON_WEATHER},
    {NAV_MARITIME, "Maritime", "MARITIME", UI_ICON_SHIP},
    {NAV_AIRCRAFT, "Aircraft", "AIRCRAFT", UI_ICON_AIRCRAFT},
    {NAV_FLEET, "Fleet Watch", "FLEET WATCH", UI_ICON_AIRCRAFT},
    {NAV_SATELLITES, "Satellites", "SATELLITES", UI_ICON_SATELLITE},
    {NAV_HEALTH, "System Health", "SYSTEM HEALTH", UI_ICON_HEALTH},
};
static const destination_t radio_routes[] = {
    {NAV_RF, "RF Operations", "RF OPERATIONS", UI_ICON_RADIO},
    {NAV_SOLAR, "Solar Conditions", "SOLAR CONDITIONS", UI_ICON_SUN},
    {NAV_BANDS, "Band Activity", "BAND ACTIVITY", UI_ICON_BANDS},
    {NAV_REACH, "Signal Reach", "SIGNAL REACH", UI_ICON_REACH},
    {NAV_SPOTTING, "Spotting", "SPOTTING", UI_ICON_SEARCH},
    {NAV_APRS, "APRS", "APRS", UI_ICON_APRS},
};
static const destination_t logs_routes[] = {
    {NAV_PARKS, "Parks on the Air", "PARKS ON THE AIR", UI_ICON_PARK},
    {NAV_MY_POTA, "My POTA", "MY POTA", UI_ICON_MOUNTAIN},
    {NAV_LOGBOOK, "Station Logbook", "STATION LOGBOOK", UI_ICON_BOOK},
    {NAV_CONTACT, "Contact Lookup", "CONTACT LOOKUP", UI_ICON_SEARCH},
    {NAV_GRID, "Ham Alerts", "HAM ALERTS", UI_ICON_BELL},
};
static const struct {
  const char *heading;
  const destination_t *routes;
  unsigned count;
} groups[] = {{"Main", main_routes, 7},
              {"Radio Operations", radio_routes, 6},
              {"Logs & Parks", logs_routes, 5}};

static void name_object(lv_obj_t *obj, const char *name) {
  /* Static descriptive metadata remains available when LVGL object naming is
   * disabled. Enable native names too when supported by the application build.
   */
  lv_obj_set_user_data(obj, (void *)name);
#if LV_USE_OBJ_NAME
  lv_obj_set_name_static(obj, name);
#endif
}
static void close_drawer(void) {
  lv_obj_t *closing = scrim;
  scrim = NULL;
  dispatch = NULL;
  if (closing)
    lv_obj_delete(closing);
}
static void close_event(lv_event_t *e) {
  /* Do not let a bubbled row/child event act as an outside tap. */
  if (lv_event_get_target_obj(e) == lv_event_get_current_target_obj(e))
    close_drawer();
}
static void choose(lv_event_t *e) {
  if (!scrim ||
      lv_event_get_target_obj(e) != lv_event_get_current_target_obj(e))
    return;
  nav_id_t id = (nav_id_t)(uintptr_t)lv_event_get_user_data(e);
  void (*fn)(nav_id_t) = dispatch;
  /* All page callbacks (including Settings and Screen Off) run after both
   * drawer owners have received their delete notifications. */
  close_drawer();
  if (fn)
    fn(id);
}
static void delete_event(lv_event_t *e) {
  if (lv_event_get_target_obj(e) == scrim) {
    scrim = NULL;
    dispatch = NULL;
  }
}
static lv_obj_t *plain_icon(lv_obj_t *parent, const char *name,
                            ui_icon_kind_t icon, int x, int y) {
  lv_obj_t *b = lv_button_create(parent);
  ui_theme_control(b, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, 48, 48);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  name_object(b, name);
  ui_icon(b, icon, 8, 8, 32, UI_ICON);
  return b;
}
static void fleet_badge(lv_event_t *event) {
  static const uint8_t points[10][2] = {{6, 0},   {8, 4}, {12, 4}, {9, 7},
                                        {10, 12}, {6, 9}, {2, 12}, {3, 7},
                                        {0, 4},   {4, 4}};
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target_obj(event), &a);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.width = 1;
  line.color = lv_color_hex((uint32_t)(uintptr_t)lv_event_get_user_data(event));
  for (unsigned i = 0; i < 10; i++) {
    line.p1 = (lv_point_precise_t){a.x1 + points[i][0], a.y1 + points[i][1]};
    line.p2 = (lv_point_precise_t){a.x1 + points[(i + 1) % 10][0],
                                   a.y1 + points[(i + 1) % 10][1]};
    lv_draw_line(lv_event_get_layer(event), &line);
  }
}
static lv_obj_t *item(lv_obj_t *parent, const destination_t *d, int x, int y,
                      int width, nav_id_t current) {
  lv_obj_t *b = lv_button_create(parent);
  ui_theme_control(b, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(UI_PANEL_SURFACE), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(UI_PAGE_SURFACE), LV_STATE_CHECKED);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, width, 46);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  name_object(b, d->name);
  bool selected = d->id == current;
  if (selected) {
    lv_obj_add_state(b, LV_STATE_CHECKED);
    lv_obj_t *accent = lv_obj_create(b);
    lv_obj_remove_style_all(accent);
    lv_obj_set_size(accent, 3, 46);
    lv_obj_set_style_bg_color(accent, lv_color_hex(UI_MINT), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  }
  uint32_t color = selected ? UI_MINT : UI_TEXT;
  ui_icon(b, d->icon, 12, 7, 32, color);
  if (d->id == NAV_FLEET) {
    lv_obj_t *star = lv_obj_create(b);
    lv_obj_remove_style_all(star);
    lv_obj_set_pos(star, 36, 2);
    lv_obj_set_size(star, 13, 13);
    lv_obj_clear_flag(star, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(star, fleet_badge, LV_EVENT_DRAW_MAIN,
                        (void *)(uintptr_t)color);
  }
  lv_obj_t *text =
      ui_text(b, d->name, UI_TYPE_SECTION, color, 82, 0, width - 94, 0);
  lv_obj_set_style_text_font(text, ui_type_font(UI_TYPE_SECTION), 0);
  /* Single line at the shared role size; native tests measure every label,
   * rather than hiding wrapping/truncation to make the layout fit. */
  lv_label_set_long_mode(text, LV_LABEL_LONG_CLIP);
  lv_obj_align(text, LV_ALIGN_LEFT_MID, 82, 0);
  lv_obj_add_event_cb(b, choose, LV_EVENT_SHORT_CLICKED,
                      (void *)(uintptr_t)d->id);
  return b;
}
static void constrain_scrolling(lv_obj_t *o, lv_obj_t *compact_list) {
  if (o != compact_list) {
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
  }
  for (unsigned i = 0; i < lv_obj_get_child_count(o); i++)
    constrain_scrolling(lv_obj_get_child(o, i), compact_list);
}
lv_obj_t *ui_navigation_create(nav_id_t current, void (*open)(nav_id_t)) {
  if (scrim)
    return NULL;
  dispatch = open;
  lv_display_t *display = lv_display_get_default();
  int screen_width = lv_display_get_horizontal_resolution(display);
  int screen_height = lv_display_get_vertical_resolution(display);
  bool compact = screen_width < 1024 || screen_height < 600;
  int width = compact ? screen_width - 44 : 1000;
  if (width < 240)
    width = screen_width;
  scrim = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(scrim);
  lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(scrim, LV_OPA_60, 0);
  lv_obj_clear_flag(scrim, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  name_object(scrim, "Navigation outside dismiss");
  lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scrim, close_event, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_event_cb(scrim, delete_event, LV_EVENT_DELETE, NULL);
  lv_obj_t *panel = lv_obj_create(scrim);
  lv_obj_set_size(panel, width, screen_height);
  lv_obj_set_pos(panel, 0, 0);
  ui_theme_surface(panel, UI_PAGE_SURFACE, 0);
  lv_obj_set_style_radius(panel, 0, 0);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  name_object(panel, "Navigation panel");
  int title_width = width - 160;
  ed_text(panel, "MISSION CONTROL", UI_TYPE_PAGE, UI_TEXT, 24, 14, title_width,
          44);
  lv_obj_t *x =
      plain_icon(panel, "Close navigation", UI_ICON_CLOSE, width - 60, 8);
  lv_obj_add_event_cb(x, close_event, LV_EVENT_SHORT_CLICKED, NULL);
  ed_wifi(panel, width - 112, 8, NULL);
  editorial_rule(panel, 24, 65, width - 48, 1);
  lv_obj_t *body = panel;
  int compact_y = 0;
  if (compact) {
    /* Explicit small-display fallback. The production 1024x600 layout never
     * scrolls; narrower previews retain every route in one grouped scroller. */
    body = lv_obj_create(panel);
    lv_obj_remove_style_all(body);
    lv_obj_set_pos(body, 24, 100);
    lv_obj_set_size(body, width - 48, screen_height - 172);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
    name_object(body, "Navigation compact route list");
  }
  lv_obj_t *active = NULL;
  for (unsigned col = 0; col < 3; col++) {
    int x_pos = compact ? 0 : 24 + (int)col * 331;
    int w = compact ? width - 48 : 310;
    int heading_y = compact ? compact_y : 78;
    lv_obj_t *heading = ui_text(body, groups[col].heading, UI_TYPE_PAGE,
                                UI_TEXT, x_pos, heading_y, w, 40);
    lv_obj_set_style_text_font(heading, &ed_section_font, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(UI_AMBER), 0);
    for (unsigned row = 0; row < groups[col].count; row++) {
      int y = (compact ? heading_y + 40 : 120) + (int)row * 52;
      lv_obj_t *b = item(body, &groups[col].routes[row], x_pos, y, w, current);
      if (groups[col].routes[row].id == current)
        active = b;
    }
    compact_y += 40 + (int)groups[col].count * 52 + 20;
  }
  if (compact && active) {
    lv_obj_update_layout(scrim);
    lv_obj_scroll_to_view(active, LV_ANIM_OFF);
  }
  editorial_rule(panel, 24, screen_height - 64, width - 48, 1);
  if (!compact) {
    editorial_rule(panel, 344, 70, 1, 476);
    editorial_rule(panel, 675, 70, 1, 476);
  }
  lv_obj_t *settings =
      plain_icon(panel, "Settings", UI_ICON_SETTINGS, 24, screen_height - 56);
  lv_obj_add_event_cb(settings, choose, LV_EVENT_SHORT_CLICKED,
                      (void *)(uintptr_t)NAV_SETTINGS);
  lv_obj_t *sleep = plain_icon(panel, "Screen Off", UI_ICON_SCREEN, width - 230,
                               screen_height - 56);
  lv_obj_add_event_cb(sleep, choose, LV_EVENT_SHORT_CLICKED,
                      (void *)(uintptr_t)NAV_SLEEP);
  ed_text(panel, "Settings", UI_TYPE_BODY, UI_TEXT, 82, screen_height - 43, 150,
          28);
  ed_text(panel, "Turn Screen Off", UI_TYPE_BODY, UI_TEXT, width - 173,
          screen_height - 43, 169, 28);
  lv_obj_set_width(settings, 220);
  lv_obj_set_width(sleep, 230);
  constrain_scrolling(scrim, compact ? body : NULL);
  return scrim;
}
