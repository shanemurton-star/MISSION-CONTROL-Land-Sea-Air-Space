#include "spotting_panel.h"
#include "editorial_widgets.h"
#include "ham_alert_service.h"
#include "sharp_map.h"
#include "spotting_country.h"
#include "spotting_footer.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "world_map_asset.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#define page_alloc(n)                                                          \
  heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define page_alloc(n) calloc(1, n)
#endif
typedef struct {
  uint64_t id;
  unsigned index;
} row_data_t;
static struct {
  lv_obj_t *root, *search, *status, *timing, *clock, *alert_label, *wifi,
      *tabs[3], *filters[4], *body, *right, *list_title, *pause, *counts,
      *empty, *map, *map_empty, *country_note, *map_detail_status;
  lv_obj_t *rows[6], *stars[6], *cells[6][6], *headers[6], *previous, *next,
      *page_number, *bands[11], *band_counts[11], *band_bars[11];
  lv_obj_t *detail_call, *detail_country, *detail_frequency, *detail_reporter,
      *detail_age, *detail_comment, *watch_status, *contact, *logbook;
  lv_obj_t *footer_details[3], *footer_issue, *footer_storage;
  lv_obj_t *page_keyboard, *popup, *editor_scroll, *call, *matching, *enabled,
      *notify, *sound, *cooldown, *editor_status, *save, *cancel, *keyboard,
      *delete_button, *filter_scroll, *checks[16];
  sharp_map_view_t *sharp;
  lv_timer_t *timer;
  sp_view_t *view;
  sp_filter_t filter;
  sp_watch_t draft;
  sp_report_t selected, *map_reports;
  void *data;
  unsigned tab, offset, map_count, filter_kind, filter_target;
  uint32_t filter_bits;
  bool paused, filter_watching, editor, waiting, delete_confirm;
  uint32_t paused_at;
  uint64_t *frozen;
  unsigned frozen_count;
  row_data_t payload[6];
  uint32_t last_revision;
  time_t last_age;
  lv_event_cb_t menu, settings, alerts;
  void (*open_contact)(const sp_report_t *),
      (*open_logbook)(const sp_report_t *);
} v;
typedef struct {
  sp_view_t view;
  sp_report_t maps[64];
  uint64_t frozen[512];
} page_data_t;
static void refresh(lv_timer_t *);
static void context(lv_event_t *);
static void watch_selected(lv_event_t *);
static void open_editor(const char *, const sp_watch_t *);
static void show_filter(unsigned, unsigned);
static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  /* Borderless structural boxes are transparent; independent top-layer
   * dialogs must cover the page so their text and input cannot bleed through. */
  if (p == lv_layer_top()) {
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_PAGE_SURFACE), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  }
  return o;
}
static lv_obj_t *text(lv_obj_t *p, const char *s, ui_type_role_t role,
                      uint32_t c, int x, int y, int w, int h) {
  lv_obj_t *o = ed_text(p, s, role, c, x, y, w, h);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
static void set(lv_obj_t *o, const char *s) {
  if (o && strcmp(lv_label_get_text(o), s)) {
    lv_label_set_text(o, s);
    lv_obj_t *p = lv_obj_get_parent(o);
    if (p && lv_obj_check_type(p, &lv_button_class) &&
        lv_obj_get_child(p, 0) == o) {
      ui_text_fit(o, UI_TYPE_BODY);
      lv_obj_center(o);
    }
  }
}
static lv_obj_t *button(lv_obj_t *p, const char *s, int x, int y, int w, int h,
                        lv_event_cb_t fn, void *data) {
  lv_obj_t *o = editorial_hit(p, x, y, w, h, NULL);
  lv_obj_set_style_anim_duration(o, 0, 0);
  lv_obj_t *label = text(o, s, UI_TYPE_BODY, UI_TEXT, 4, 0, w - 8, h);
  lv_obj_set_height(label, LV_SIZE_CONTENT);
  ui_text_fit(label, UI_TYPE_BODY);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(label);
  if (fn)
    lv_obj_add_event_cb(o, fn, LV_EVENT_SHORT_CLICKED, data);
  return o;
}
static void accent(lv_obj_t *b, bool on) {
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(b, on ? 2 : 0, 0);
  lv_obj_set_style_border_color(b, lv_color_hex(UI_MINT), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(b, 0),
                              lv_color_hex(on ? UI_MINT : UI_TEXT), 0);
}
static bool touching(void) {
  for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i))
    if (lv_indev_get_state(i) == LV_INDEV_STATE_PRESSED)
      return true;
  return false;
}
static uint32_t band_color(unsigned b) {
  const uint32_t colors[] = {0xffa72d, 0xffc733, 0xf0ef5b, 0x8eeb48,
                             0x5af490, 0x00d6e7, 0x3e9ef5, 0x9478ef,
                             0xbf67f4, 0xd266ee, 0xfb7bd1};
  return colors[b < 11 ? b : 5];
}
static void age(const sp_report_t *p, char *out, size_t n) {
  time_t now = time(NULL);
  if (p->flags & SP_EVENT) {
    if (p->event_utc > now + 30) {
      snprintf(out, n, "Future time");
      return;
    }
    long long sec = now > p->event_utc ? now - p->event_utc : 0;
    if (sec < 60)
      snprintf(out, n, "%llds", sec);
    else if (sec < 3600)
      snprintf(out, n, "%lldm", sec / 60);
    else
      snprintf(out, n, "%lldh", sec / 3600);
  } else
    snprintf(out, n, "Seen / no UTC");
}
static const char *state_name(sp_source_state_t s) {
  const char *names[] = {"unconfigured", "connecting",   "connected",
                         "limited",      "stale",        "disconnected",
                         "error",        "rate limited", "empty sample"};
  return names[s <= SP_EMPTY ? s : SP_ERROR];
}
static void star_draw(lv_event_t *e) {
  unsigned row = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  if (row >= v.view->rows)
    return;
  bool saved = v.tab == 1 || v.view->saved[row];
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target_obj(e), &a);
  lv_layer_t *layer = lv_event_get_layer(e);
  float cx = (a.x1 + a.x2) / 2.f, cy = (a.y1 + a.y2) / 2.f;
  lv_point_precise_t points[10];
  for (unsigned i = 0; i < 10; i++) {
    float angle = (-90.f + (float)i * 36.f) * .01745329252f,
          r = i % 2 ? 5.2f : 11.5f;
    points[i] =
        (lv_point_precise_t){cx + cosf(angle) * r, cy + sinf(angle) * r};
  }
  if (saved) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(UI_AMBER);
    d.opa = LV_OPA_COVER;
    for (unsigned i = 0; i < 10; i++) {
      d.p[0] = (lv_point_precise_t){cx, cy};
      d.p[1] = points[i];
      d.p[2] = points[(i + 1) % 10];
      lv_draw_triangle(layer, &d);
    }
  }
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.width = 1;
  line.color = lv_color_hex(UI_AMBER);
  for (unsigned i = 0; i < 10; i++) {
    line.p1 = points[i];
    line.p2 = points[(i + 1) % 10];
    lv_draw_line(layer, &line);
  }
}
static void popup_close(lv_event_t *e) {
  (void)e;
  if (v.popup) {
    lv_obj_delete(v.popup);
    v.popup = NULL;
  }
  memset(v.footer_details, 0, sizeof(v.footer_details));
  v.footer_issue = v.footer_storage = NULL;
  v.editor = v.waiting = v.delete_confirm = false;
  v.keyboard = v.page_keyboard;
  v.editor_scroll = v.call = v.matching = v.enabled = v.notify = v.sound =
      v.cooldown = v.editor_status = v.save = v.cancel = v.delete_button = NULL;
  v.filter_scroll = NULL;
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void keyboard_done(lv_event_t *e) {
  (void)e;
  if (!v.keyboard)
    return;
  lv_keyboard_set_textarea(v.keyboard, NULL);
  lv_obj_add_flag(v.keyboard, LV_OBJ_FLAG_HIDDEN);
  if (v.editor_scroll) {
    lv_obj_set_height(v.editor_scroll, 398);
    lv_obj_set_y(v.save, 508);
    lv_obj_set_y(v.cancel, 508);
    if (v.delete_button)
      lv_obj_set_y(v.delete_button, 508);
  }
}
static void focus(lv_event_t *e) {
  if (!v.keyboard)
    return;
  lv_keyboard_set_textarea(v.keyboard, lv_event_get_target_obj(e));
  lv_obj_remove_flag(v.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(v.keyboard);
  if (v.editor_scroll) {
    lv_obj_set_height(v.editor_scroll, 144);
    lv_obj_set_y(v.save, 270);
    lv_obj_set_y(v.cancel, 270);
    if (v.delete_button)
      lv_obj_set_y(v.delete_button, 270);
    lv_obj_scroll_to_view(lv_event_get_target_obj(e), LV_ANIM_OFF);
  }
}
static lv_obj_t *keyboard(lv_obj_t *parent) {
  lv_obj_t *k = lv_keyboard_create(parent);
  lv_obj_set_align(k, LV_ALIGN_TOP_LEFT);
  lv_obj_set_pos(k, 12, 326);
  lv_obj_set_size(k, 1000, 262);
  lv_obj_add_event_cb(k, keyboard_done, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(k, keyboard_done, LV_EVENT_CANCEL, NULL);
  lv_obj_add_flag(k, LV_OBJ_FLAG_HIDDEN);
  return k;
}
static void edit_focus(lv_event_t *e) { focus(e); }
static void editor_toggle(lv_event_t *e) {
  unsigned which = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  bool checked = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
  if (which == 0)
    v.draft.enabled = checked;
  else if (which == 1)
    v.draft.notify = checked;
  else
    v.draft.sound = checked;
}
static void editor_save(lv_event_t *e) {
  (void)e;
  char call[20];
  if (!sp_call(call, lv_textarea_get_text(v.call))) {
    keyboard_done(NULL);
    set(v.editor_status,
        "Enter a full callsign (letters, numbers, / or -), max 19 characters.");
    return;
  }
  snprintf(v.draft.call, 20, "%s", call);
  v.draft.base = lv_dropdown_get_selected(v.matching) == 1;
  const unsigned cooldowns[] = {60, 300, 600, 900, 1800, 3600};
  v.draft.cooldown = cooldowns[lv_dropdown_get_selected(v.cooldown)];
  esp_err_t err = spotting_service_watch(&v.draft);
  if (err != ESP_OK) {
    keyboard_done(NULL);
    set(v.editor_status, "Could not queue watch / setup loading, read-only, or "
                         "busy. Draft retained.");
    return;
  }
  v.waiting = true;
  lv_obj_add_state(v.save, LV_STATE_DISABLED);
  set(v.editor_status,
      "Saving watch / prior committed rules retained until verified");
  keyboard_done(NULL);
}
static void editor_delete(lv_event_t *e) {
  (void)e;
  if (!v.delete_confirm) {
    v.delete_confirm = true;
    set(lv_obj_get_child(v.delete_button, 0), "CONFIRM DELETE");
    set(v.editor_status,
        "Delete this saved watch? Tap Confirm Delete, or Cancel.");
    return;
  }
  esp_err_t err = spotting_service_delete(v.draft.id);
  if (err == ESP_OK)
    popup_close(NULL);
  else
    set(v.editor_status, "Delete could not be queued; watch retained.");
}
static void editor_filters(lv_event_t *e) {
  unsigned which = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  show_filter(which, 1);
}
static lv_obj_t *choice(lv_obj_t *p, const char *options, int x, int y, int w) {
  lv_obj_t *o = lv_dropdown_create(p);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, 48);
  ui_theme_control(o, 0);
  lv_obj_set_style_anim_duration(o, 0, 0);
  lv_obj_set_style_text_font(o, ui_type_font(UI_TYPE_BODY), 0);
  lv_dropdown_set_options(o, options);
  return o;
}
static void open_editor(const char *call, const sp_watch_t *old) {
  if (v.popup)
    return;
  keyboard_done(NULL);
  memset(&v.draft, 0, sizeof(v.draft));
  if (old)
    v.draft = *old;
  else {
    v.draft = (sp_watch_t){.bands = SP_ALL_BANDS,
                           .modes = SP_ALL_MODES,
                           .sources = SP_ALL_SOURCES,
                           .enabled = true,
                           .notify = true,
                           .cooldown = 600};
    if (call)
      snprintf(v.draft.call, 20, "%s", call);
  }
  v.popup = box(lv_layer_top(), 0, 0, 1024, 600);
  lv_obj_set_style_bg_color(v.popup, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_add_flag(v.popup, LV_OBJ_FLAG_CLICKABLE);
  v.editor = true;
  v.editor_scroll = lv_obj_create(v.popup);
  lv_obj_remove_style_all(v.editor_scroll);
  lv_obj_set_pos(v.editor_scroll, 24, 60);
  lv_obj_set_size(v.editor_scroll, 976, 398);
  lv_obj_set_scroll_dir(v.editor_scroll, LV_DIR_VER);
  text(v.popup, old ? "EDIT SAVED WATCH" : "ADD CALLSIGN WATCH", UI_TYPE_PAGE,
       UI_TEXT, 24, 8, 850, 44);
  text(v.editor_scroll, "CALLSIGN / SAVE EVEN WITH NO CURRENT REPORTS",
       UI_TYPE_CAPTION, UI_MUTED, 0, 0, 900, 22);
  v.call = lv_textarea_create(v.editor_scroll);
  lv_obj_set_pos(v.call, 0, 30);
  lv_obj_set_size(v.call, 420, 54);
  ui_theme_control(v.call, 8);
  lv_textarea_set_one_line(v.call, true);
  lv_obj_set_size(v.call, 420, 54);
  lv_obj_set_style_text_font(v.call, ui_type_font(UI_TYPE_BODY), 0);
  lv_textarea_set_max_length(v.call, 19);
  lv_textarea_set_text(v.call, v.draft.call);
  lv_obj_add_event_cb(v.call, edit_focus, LV_EVENT_FOCUSED, NULL);
  lv_obj_add_event_cb(v.call, edit_focus, LV_EVENT_PRESSED, NULL);
  v.matching = choice(v.editor_scroll, "Exact full call\nValidated base call",
                      446, 30, 470);
  lv_dropdown_set_selected(v.matching, v.draft.base ? 1 : 0);
  lv_obj_t **toggles[] = {&v.enabled, &v.notify, &v.sound};
  const char *names[] = {"Watch enabled", "Notifications enabled",
                         "Sound (global sound must also be on)"};
  for (unsigned i = 0; i < 3; i++) {
    *toggles[i] = lv_checkbox_create(v.editor_scroll);
    lv_obj_set_pos(*toggles[i], i == 2 ? 0 : i * 380, i == 2 ? 146 : 100);
    lv_obj_set_size(*toggles[i], i == 2 ? 900 : 350, 42);
    lv_checkbox_set_text(*toggles[i], names[i]);
    lv_obj_set_style_text_font(*toggles[i], ui_type_font(UI_TYPE_BODY), 0);
    if (i == 0 ? v.draft.enabled : i == 1 ? v.draft.notify : v.draft.sound)
      lv_obj_add_state(*toggles[i], LV_STATE_CHECKED);
    lv_obj_add_event_cb(*toggles[i], editor_toggle, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)i);
  }
  button(v.editor_scroll, "BANDS", 0, 204, 290, 46, editor_filters, (void *)0);
  button(v.editor_scroll, "MODES", 312, 204, 290, 46, editor_filters,
         (void *)1);
  button(v.editor_scroll, "SOURCES", 624, 204, 290, 46, editor_filters,
         (void *)2);
  text(v.editor_scroll, "COOLDOWN PER CALL / BAND / MODE", UI_TYPE_CAPTION,
       UI_MUTED, 0, 268, 500, 24);
  v.cooldown = choice(
      v.editor_scroll,
      "1 minute\n5 minutes\n10 minutes\n15 minutes\n30 minutes\n60 minutes",
      500, 260, 414);
  unsigned index = v.draft.cooldown == 60     ? 0
                   : v.draft.cooldown == 300  ? 1
                   : v.draft.cooldown == 900  ? 3
                   : v.draft.cooldown == 1800 ? 4
                   : v.draft.cooldown == 3600 ? 5
                                              : 2;
  lv_dropdown_set_selected(v.cooldown, index);
  text(v.editor_scroll,
       "Base matching accepts validated portable forms (K8ABC/P, F/K8ABC); "
       "ambiguous forms use exact matching. Display filters and Pause never "
       "change watch processing.",
       UI_TYPE_SMALL, UI_MUTED, 0, 322, 914, 64);
  v.editor_status = text(v.popup,
                         "New alerts require a known event no older than 5 "
                         "minutes. Quiet hours retain the inbox.",
                         UI_TYPE_SMALL, UI_MUTED, 24, 464, 976, 38);
  v.save = button(v.popup, "SAVE WATCH", 24, 508, 300, 52, editor_save, NULL);
  accent(v.save, true);
  v.cancel = button(v.popup, "CANCEL", 350, 508, 300, 52, popup_close, NULL);
  v.delete_button = old ? button(v.popup, "DELETE WATCH", 676, 508, 300, 52,
                                 editor_delete, NULL)
                        : NULL;
  v.keyboard = keyboard(v.popup);
}
static void detail_watch(lv_event_t *e) {
  (void)e;
  popup_close(NULL);
  watch_selected(NULL);
}
static void expand_detail(lv_event_t *e) {
  (void)e;
  if (v.popup || !v.selected.call[0])
    return;
  keyboard_done(NULL);
  v.popup = box(lv_layer_top(), 0, 0, 1024, 600);
  lv_obj_set_style_bg_color(v.popup, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_add_flag(v.popup, LV_OBJ_FLAG_CLICKABLE);
  const sp_report_t *p = &v.selected;
  char s[512];
  text(v.popup, p->call, UI_TYPE_PAGE, UI_MINT, 24, 12, 950, 44);
  snprintf(s, sizeof(s), "%.6f MHz / %s / %s", p->hz / 1000000.,
           sp_mode_name(p->mode), spotting_source_name(p->source));
  text(v.popup, s, UI_TYPE_SECTION, UI_TEXT, 24, 68, 950, 34);
  snprintf(s, sizeof(s), "Reported by %s / %s",
           p->reporter[0] ? p->reporter : "not supplied",
           p->flags & SP_CACHED     ? "saved evidence"
           : p->flags & SP_BASELINE ? "baseline observation"
                                    : "received report");
  text(v.popup, s, UI_TYPE_BODY, UI_MUTED, 24, 112, 950, 28);
  char event[48] = "Event UTC not supplied",
       receipt[48] = "Receipt UTC unknown";
  struct tm tm;
  time_t at = p->event_utc;
  if ((p->flags & SP_EVENT) && gmtime_r(&at, &tm))
    strftime(event, sizeof(event), "Event %b %d %Y %H:%M:%S UTC", &tm);
  at = p->received_utc;
  if (at > 1704067200 && gmtime_r(&at, &tm))
    strftime(receipt, sizeof(receipt), "Receipt %b %d %Y %H:%M:%S UTC", &tm);
  snprintf(s, sizeof(s), "%s%s / %s", event,
           p->flags & SP_MINUTE ? " (minute resolution)" : "", receipt);
  text(v.popup, s, UI_TYPE_CAPTION, UI_MUTED, 24, 154, 950, 40);
  if (p->flags & SP_PARK)
    snprintf(s, sizeof(s), "%s / park %.4f, %.4f; not a station GPS fix",
             p->park, p->latitude, p->longitude);
  else if (p->flags & SP_GRID)
    snprintf(s, sizeof(s), "%s grid centre %.4f, %.4f / %s", p->grid,
             p->latitude, p->longitude,
             strlen(p->grid) == 4 ? "1 degree latitude x 2 degrees longitude"
                                  : "2.5 arcmin latitude x 5 arcmin longitude");
  else if (p->flags & SP_STATION)
    snprintf(s, sizeof(s), "Reported station position %.4f, %.4f", p->latitude,
             p->longitude);
  else
    snprintf(
        s, sizeof(s),
        "Location not supplied / retained in the list without a map marker");
  text(v.popup, s, UI_TYPE_BODY, UI_TEXT, 24, 208, 950, 40);
  char snr[24] = "SNR --", wpm[24] = "WPM --";
  if (p->snr != INT16_MIN)
    snprintf(snr, sizeof(snr), "SNR %d dB", p->snr);
  if (p->wpm != INT16_MIN)
    snprintf(wpm, sizeof(wpm), "%d WPM", p->wpm);
  char frequency_quality[96];
  if (p->flags & SP_APPROX_FREQ)
    snprintf(frequency_quality, sizeof(frequency_quality),
             "legacy MHz, approximate");
  else if (p->precision_hz)
    snprintf(frequency_quality, sizeof(frequency_quality),
             "%lu Hz source resolution", (unsigned long)p->precision_hz);
  else
    snprintf(frequency_quality, sizeof(frequency_quality),
             "source resolution not supplied");
  snprintf(s, sizeof(s), "%s / %s / raw mode: %s / %s", snr, wpm,
           p->raw_mode[0] ? p->raw_mode : "not supplied", frequency_quality);
  text(v.popup, s, UI_TYPE_CAPTION, UI_MUTED, 24, 266, 950, 40);
  text(v.popup, "PROVIDER COMMENT", UI_TYPE_CAPTION, UI_MUTED, 24, 320, 950,
       26);
  lv_obj_t *comment =
      text(v.popup, p->comment[0] ? p->comment : "No comment supplied",
           UI_TYPE_BODY, UI_TEXT, 24, 356, 950, 110);
  lv_label_set_long_mode(comment, LV_LABEL_LONG_WRAP);
  button(v.popup, "CONTACT LOOKUP", 24, 516, 226, 48, context, NULL);
  button(v.popup, "LOGBOOK", 274, 516, 226, 48, context, (void *)1);
  button(v.popup, "WATCH", 524, 516, 226, 48, detail_watch, NULL);
  button(v.popup, "CLOSE", 774, 516, 226, 48, popup_close, NULL);
}
static void country_help(lv_event_t *e) {
  (void)e;
  popup_close(NULL);
  v.popup = box(lv_layer_top(), 0, 0, 1024, 600);
  text(v.popup, "COUNTRY / CALLSIGN ESTIMATE", UI_TYPE_PAGE, UI_TEXT, 24, 24,
       976, 52);
  lv_obj_t *note = text(
      v.popup,
      "Country is estimated offline from common callsign allocations. It is "
      "not a verified operating location or a complete DXCC database.\n\n"
      "Supported portable operating prefixes take precedence. Maritime-mobile, "
      "air-mobile, ambiguous and unsupported calls show --.\n\n"
      "Country estimates never create map markers, change saved reports, or "
      "make additional lookup requests. Tap a report for its full callsign "
      "and available location evidence.",
      UI_TYPE_BODY, UI_MUTED, 32, 112, 960, 350);
  lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
  button(v.popup, "CLOSE", 350, 516, 324, 52, popup_close, NULL);
}
static void watch_selected(lv_event_t *e) {
  (void)e;
  sp_watch_t rule;
  if (v.selected.call[0] &&
      (spotting_service_watch_find(v.selected.call, false, &rule) ||
       spotting_service_watch_find(v.selected.call, true, &rule)))
    open_editor(NULL, &rule);
  else
    open_editor(v.selected.call[0] ? v.selected.call
                                   : lv_textarea_get_text(v.search),
                NULL);
}
static void add_search(lv_event_t *e) {
  (void)e;
  open_editor(lv_textarea_get_text(v.search), NULL);
}
static void select_row(lv_event_t *e) {
  row_data_t *payload = lv_event_get_user_data(e);
  if (!payload || payload->index >= v.view->rows)
    return;
  if (v.tab == 1) {
    sp_watch_t rule;
    if (spotting_service_watch_copy((uint32_t)payload->id, &rule))
      open_editor(NULL, &rule);
  } else {
    sp_report_t selected;
    if (spotting_service_report(payload->id, &selected))
      v.selected = selected;
    v.last_revision = UINT32_MAX;
    refresh(NULL);
  }
}
static void star_row(lv_event_t *e) {
  unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  if (index >= v.view->rows)
    return;
  if (v.tab == 1)
    open_editor(NULL, v.view->watch_rows + index);
  else {
    const sp_report_t *p = v.view->reports + index;
    sp_watch_t rule;
    if (spotting_service_watch_find(p->call, false, &rule) ||
        spotting_service_watch_find(p->call, true, &rule))
      open_editor(NULL, &rule);
    else
      open_editor(p->call, NULL);
  }
}
static void context(lv_event_t *e) {
  if (!v.selected.call[0])
    return;
  if (lv_event_get_user_data(e)) {
    if (v.open_logbook)
      v.open_logbook(&v.selected);
  } else if (v.open_contact)
    v.open_contact(&v.selected);
}
static void page(lv_event_t *e) {
  bool next = (uintptr_t)lv_event_get_user_data(e);
  if (next) {
    if (v.offset + 6 < v.view->matched)
      v.offset += 6;
  } else if (v.offset >= 6)
    v.offset -= 6;
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void pause_list(lv_event_t *e) {
  (void)e;
  v.paused = !v.paused;
  if (v.paused) {
    v.frozen_count = spotting_service_freeze(&v.filter, v.frozen);
    v.paused_at = v.view->accepted;
  } else {
    v.offset = 0;
    unsigned n = spotting_service_freeze(&v.filter, v.frozen);
    for (unsigned i = 0; i < n; i++)
      if (v.frozen[i] == v.selected.id) {
        v.offset = (i / 6) * 6;
        break;
      }
  }
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void search(lv_event_t *e) {
  (void)e;
  snprintf(v.filter.search, 20, "%s", lv_textarea_get_text(v.search));
  v.offset = 0;
  if (v.paused)
    v.frozen_count = spotting_service_freeze(&v.filter, v.frozen);
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void tab(lv_event_t *e) {
  v.tab = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  v.offset = 0;
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void band(lv_event_t *e) {
  unsigned i = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  v.filter.bands = v.filter.bands == (1U << i) ? SP_ALL_BANDS : 1U << i;
  v.tab = 0;
  v.offset = 0;
  if (v.paused)
    v.frozen_count = spotting_service_freeze(&v.filter, v.frozen);
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void check_filter(lv_event_t *e) {
  unsigned bit = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  if (lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED))
    v.filter_bits |= 1U << bit;
  else
    v.filter_bits &= ~(1U << bit);
}
static void all_filter(lv_event_t *e) {
  (void)e;
  unsigned count = v.filter_kind == 0   ? 16
                   : v.filter_kind == 1 ? SP_MODE_COUNT
                                        : 3;
  v.filter_bits = (1U << count) - 1;
  for (unsigned i = 0; i < count; i++)
    lv_obj_add_state(v.checks[i], LV_STATE_CHECKED);
}
static void apply_filter(lv_event_t *e) {
  (void)e;
  if (!v.filter_bits)
    return;
  uint32_t *bands = v.filter_target ? &v.draft.bands : &v.filter.bands;
  uint16_t *modes = v.filter_target ? &v.draft.modes : &v.filter.modes;
  uint8_t *sources = v.filter_target ? &v.draft.sources : &v.filter.sources;
  if (v.filter_kind == 0)
    *bands = v.filter_bits;
  else if (v.filter_kind == 1)
    *modes = v.filter_bits;
  else
    *sources = v.filter_bits;
  lv_obj_t *popup = v.filter_scroll;
  v.filter_scroll = NULL;
  lv_obj_delete(popup);
  if (!v.filter_target) {
    v.popup = NULL;
    v.offset = 0;
    if (v.paused)
      v.frozen_count = spotting_service_freeze(&v.filter, v.frozen);
    v.last_revision = UINT32_MAX;
    refresh(NULL);
  }
}
static void cancel_filter(lv_event_t *e) {
  (void)e;
  if (v.filter_target) {
    lv_obj_delete(v.filter_scroll);
    v.filter_scroll = NULL;
  } else
    popup_close(NULL);
}
static void show_filter(unsigned kind, unsigned target) {
  if (kind > 2 || (!target && v.popup) || v.filter_scroll)
    return;
  v.filter_kind = kind;
  v.filter_target = target;
  v.filter_bits = kind == 0   ? (target ? v.draft.bands : v.filter.bands)
                  : kind == 1 ? (target ? v.draft.modes : v.filter.modes)
                              : (target ? v.draft.sources : v.filter.sources);
  lv_obj_t *overlay = box(target ? v.popup : lv_layer_top(), 0, 0, 1024, 600);
  lv_obj_set_style_bg_color(overlay, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
  if (!target)
    v.popup = overlay;
  v.filter_scroll = overlay;
  text(overlay,
       kind == 0   ? "SELECT BANDS"
       : kind == 1 ? "SELECT MODES"
                   : "SELECT SOURCES",
       UI_TYPE_PAGE, UI_TEXT, 24, 12, 750, 44);
  lv_obj_t *scroll = box(overlay, 24, 72, 976, 404);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
  unsigned count = kind == 0 ? 16 : kind == 1 ? SP_MODE_COUNT : 3;
  for (unsigned i = 0; i < count; i++) {
    lv_obj_t *c = lv_checkbox_create(scroll);
    v.checks[i] = c;
    lv_obj_set_pos(c, (i % 2) * 450, (i / 2) * 48);
    lv_obj_set_size(c, 430, 44);
    const char *name = kind == 0   ? sp_band_name(i)
                       : kind == 1 ? sp_mode_name(i)
                       : i == 0    ? "Cluster (operator-filtered)"
                       : i == 1    ? "PSK (regional sample)"
                                   : "POTA (park reports)";
    lv_checkbox_set_text(c, name);
    lv_obj_set_style_text_font(c, ui_type_font(UI_TYPE_BODY), 0);
    if (v.filter_bits & (1U << i))
      lv_obj_add_state(c, LV_STATE_CHECKED);
    lv_obj_add_event_cb(c, check_filter, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)i);
  }
  if (kind == 2) {
    char scope[600];
    snprintf(scope, sizeof(scope),
             "COVERAGE IS LIMITED\nCluster: server filters and upstream scope "
             "vary.\nPSK: regional sample, at most 40 reports; Band Activity "
             "modes apply.\nPOTA: provider events before nearest-32 selection; "
             "bounded 64-slot queue.\nRetained list: at most 512 reports. "
             "Unknown-location reports stay in Spots.\nParser rejects: %lu / "
             "queue drops: %lu. Hold Sources for diagnostics.",
             (unsigned long)v.view->sources[0].malformed,
             (unsigned long)v.view->sources[2].dropped);
    lv_obj_t *note =
        text(scroll, scope, UI_TYPE_BODY, UI_MUTED, 0, 116, 930, 250);
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
  }
  button(overlay, "ALL", 24, 508, 286, 52, all_filter, NULL);
  button(overlay, "APPLY", 362, 508, 286, 52, apply_filter, NULL);
  button(overlay, "CANCEL", 700, 508, 286, 52, cancel_filter, NULL);
}
static void source_info(lv_event_t *e) {
  (void)e;
  if (v.popup)
    return;
  v.popup = box(lv_layer_top(), 92, 80, 840, 440);
  text(v.popup, "SOURCE COVERAGE / DIAGNOSTICS", UI_TYPE_SECTION, UI_TEXT, 24,
       20, 790, 36);
  char line[460];
  for (unsigned i = 0; i < 3; i++) {
    const sp_source_status_t *p = v.view->sources + i;
    snprintf(line, sizeof(line),
             "%s / %s\n%s\nAccepted %lu / malformed %lu / dropped %lu",
             spotting_source_name(1U << i), state_name(p->state), p->scope,
             (unsigned long)p->reports, (unsigned long)p->malformed,
             (unsigned long)p->dropped);
    lv_obj_t *l =
        text(v.popup, line, UI_TYPE_BODY, UI_MUTED, 24, 70 + i * 92, 790, 86);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
  button(v.popup, "CLOSE", 620, 374, 196, 44, popup_close, NULL);
}
static void filter(lv_event_t *e) {
  unsigned kind = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  if (kind < 3)
    show_filter(kind, 0);
  else {
    v.filter.age_minutes = v.filter.age_minutes == 5    ? 15
                           : v.filter.age_minutes == 15 ? 30
                           : v.filter.age_minutes == 30 ? 60
                                                        : 5;
    v.offset = 0;
    v.last_revision = UINT32_MAX;
    refresh(NULL);
  }
}
static void draw_map(lv_event_t *e) {
  lv_area_t a;
  lv_obj_get_coords(v.body, &a);
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_area_t sharp_area = {a.x1 + 13, a.y1 + 6, a.x1 + 13 + 623, a.y1 + 6 + 311};
  sharp_map_draw(v.sharp, layer, &sharp_area);
  for (unsigned i = 0; i < v.map_count; i++) {
    const sp_report_t *p = v.map_reports + i;
    if (!(p->flags & (SP_STATION | SP_PARK | SP_GRID)))
      continue;
    int x = a.x1 + 13 + (p->longitude + 180) / 360 * 624,
        y = a.y1 + 6 + (90 - p->latitude) / 180 * 312;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = p->flags & SP_PARK ? 2 : LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(band_color(p->band));
    d.bg_opa = LV_OPA_COVER;
    d.border_width = p->id == v.selected.id ? 2 : 0;
    d.border_color = lv_color_hex(UI_TEXT);
    lv_area_t dot = {x - 3, y - 3, x + 3, y + 3};
    lv_draw_rect(layer, &d, &dot);
    if (p->flags & SP_REPORTER) {
      int rx = a.x1 + 13 + (p->reporter_longitude + 180) / 360 * 624,
          ry = a.y1 + 6 + (90 - p->reporter_latitude) / 180 * 312;
      lv_draw_line_dsc_t line;
      lv_draw_line_dsc_init(&line);
      line.p1 = (lv_point_precise_t){x, y};
      line.p2 = (lv_point_precise_t){rx, ry};
      line.color = lv_color_hex(UI_ACCENT_BLUE);
      line.width = 1;
      line.opa = LV_OPA_40;
      lv_draw_line(layer, &line);
      dot = (lv_area_t){rx - 3, ry - 3, rx + 3, ry + 3};
      d.bg_color = lv_color_hex(UI_TEXT);
      lv_draw_rect(layer, &d, &dot);
    }
  }
}
static void list_gesture(lv_event_t *e) {
  (void)e;
  if (v.tab == 2 || !lv_indev_active())
    return;
  lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
  if (d == LV_DIR_TOP && v.offset + SP_PAGE_ROWS < v.view->matched)
    v.offset += SP_PAGE_ROWS;
  else if (d == LV_DIR_BOTTOM && v.offset)
    v.offset -= SP_PAGE_ROWS;
  else
    return;
  lv_indev_wait_release(lv_indev_active());
  v.last_revision = UINT32_MAX;
  refresh(NULL);
}
static void map_select(lv_event_t *e) {
  (void)e;
  lv_indev_t *input = lv_indev_active();
  if (!input)
    return;
  lv_point_t point;
  lv_indev_get_point(input, &point);
  lv_area_t a;
  lv_obj_get_coords(v.body, &a);
  float best = 144;
  int index = -1;
  for (unsigned i = 0; i < v.map_count; i++) {
    const sp_report_t *p = v.map_reports + i;
    float x = a.x1 + 13 + (p->longitude + 180) / 360 * 624,
          y = a.y1 + 6 + (90 - p->latitude) / 180 * 312;
    float dx = point.x - x, dy = point.y - y, d = dx * dx + dy * dy;
    if (d < best) {
      best = d;
      index = i;
    }
  }
  if (index >= 0) {
    v.selected = v.map_reports[index];
    v.last_revision = UINT32_MAX;
    refresh(NULL);
  }
}
static void detail(void) {
  char s[256];
  if (!v.selected.call[0]) {
    set(v.detail_call, "Select a spot");
    lv_obj_set_style_text_color(v.detail_call, lv_color_hex(UI_TEXT), 0);
    ui_text_fit(v.detail_call, UI_TYPE_PAGE);
    set(v.detail_country, "");
    set(v.detail_frequency, "");
    set(v.detail_reporter, "");
    set(v.detail_age, "");
    set(v.detail_comment,
        "Tap a row to view details. Use a star to save its callsign.");
    set(v.watch_status, "");
    lv_obj_add_state(v.contact, LV_STATE_DISABLED);
    lv_obj_add_state(v.logbook, LV_STATE_DISABLED);
    return;
  }
  const sp_report_t *p = &v.selected;
  lv_obj_remove_state(v.contact, LV_STATE_DISABLED);
  lv_obj_remove_state(v.logbook, LV_STATE_DISABLED);
  set(v.detail_call, p->call);
  lv_obj_set_style_text_color(v.detail_call, lv_color_hex(UI_MINT), 0);
  const char *country = spotting_country_estimate(p->call);
  snprintf(s, sizeof(s), "%s%s", country,
           country[0] ? " / callsign estimate" : "Country not resolved");
  set(v.detail_country, s);
  ed_identity(v.detail_call);
  snprintf(s, sizeof(s), "%.4f MHz / %s", p->hz / 1000000.,
           sp_mode_name(p->mode));
  set(v.detail_frequency, s);
  ui_text_fit(v.detail_frequency, UI_TYPE_SECTION);
  snprintf(s, sizeof(s), "Reported by %s / %s",
           p->reporter[0] ? p->reporter : "not supplied",
           spotting_source_name(p->source));
  set(v.detail_reporter, s);
  char elapsed[32];
  age(p, elapsed, sizeof(elapsed));
  if (p->flags & SP_EVENT) {
    time_t at = p->event_utc;
    struct tm tm;
    gmtime_r(&at, &tm);
    char date[40];
    strftime(date, sizeof(date), "%b %d %H:%M UTC", &tm);
    snprintf(s, sizeof(s), "%s / %s%s", date, elapsed,
             p->flags & SP_MINUTE ? " (minute precision)" : "");
  } else
    snprintf(s, sizeof(s), "First seen / event time not supplied");
  char quality[64] = "";
  if (p->snr != INT16_MIN && p->wpm != INT16_MIN)
    snprintf(quality, sizeof(quality), "\n%+d dB SNR / %d WPM", p->snr, p->wpm);
  else if (p->snr != INT16_MIN)
    snprintf(quality, sizeof(quality), "\n%+d dB SNR", p->snr);
  else if (p->wpm != INT16_MIN)
    snprintf(quality, sizeof(quality), "\n%d WPM", p->wpm);
  strncat(s, quality, sizeof(s) - strlen(s) - 1);
  set(v.detail_age, s);
  char location[80] = "Location not supplied";
  if (p->flags & SP_PARK)
    snprintf(location, sizeof(location),
             "%s / park coordinates, not station GPS", p->park);
  else if (p->flags & SP_GRID)
    snprintf(location, sizeof(location), "%s / %u-character grid centre",
             p->grid, (unsigned)strlen(p->grid));
  else if (p->flags & SP_STATION)
    snprintf(location, sizeof(location), "Reported station %.3f, %.3f",
             p->latitude, p->longitude);
  snprintf(s, sizeof(s), "%s%s%s", location, p->comment[0] ? " / " : "",
           p->comment);
  set(v.detail_comment, s);
  sp_watch_t w;
  bool saved = spotting_service_watch_find(p->call, false, &w) ||
               spotting_service_watch_find(p->call, true, &w);
  set(v.watch_status, !saved                  ? "Not saved"
                      : w.enabled && w.notify ? "Saved / Alerts on"
                                              : "Saved / Alerts paused");
  lv_obj_set_style_text_color(v.watch_status,
                              lv_color_hex(saved ? UI_AMBER : UI_MUTED), 0);
}
static void footer_render(void) {
  spotting_footer_t f;
  spotting_footer_format(v.view, &f);
  set(v.status, f.issue);
  set(v.timing, f.timing);
  set(v.footer_issue, f.issue);
  if (v.footer_storage) {
    char storage[128];
    snprintf(storage, sizeof(storage), "History: %s / Rules: %s",
             v.view->history_available ? "SD, bounded evidence"
                                       : "RAM only; SD unavailable",
             v.view->save_error != ESP_OK ? "save failed"
             : v.view->readonly           ? "read-only"
             : v.view->saving             ? "saving"
             : v.view->ready              ? "ready"
                                          : "loading");
    set(v.footer_storage, storage);
  }
  lv_obj_set_style_text_color(v.status,
                              lv_color_hex(f.severity == 2 ? 0xFF6B6B
                                           : f.severity    ? UI_AMBER
                                                           : UI_MUTED),
                              0);
  lv_obj_set_style_opa(lv_obj_get_child(v.wifi, 0),
                       v.view->wifi_online ? LV_OPA_COVER : LV_OPA_40, 0);
  for (unsigned i = 0; i < 3; i++)
    if (v.footer_details[i])
      set(v.footer_details[i], f.source[i]);
}
static void footer_open(lv_event_t *e) {
  (void)e;
  popup_close(NULL);
  v.popup = box(lv_layer_top(), 0, 0, 1024, 600);
  text(v.popup, "SOURCE STATUS / OWNER SCHEDULES", UI_TYPE_PAGE, UI_TEXT, 24,
       20, 976, 48);
  for (unsigned i = 0; i < 3; i++) {
    v.footer_details[i] =
        text(v.popup, "", UI_TYPE_BODY, UI_TEXT, 32, 96 + i * 96, 960, 34);
    text(v.popup, v.view->sources[i].scope, UI_TYPE_SMALL, UI_MUTED, 32,
         134 + i * 96, 960, 38);
  }
  v.footer_issue = text(v.popup, "", UI_TYPE_BODY, UI_AMBER, 32, 378, 960, 28);
  v.footer_storage =
      text(v.popup, "", UI_TYPE_SMALL, UI_MUTED, 32, 408, 960, 24);
  lv_obj_t *note = text(v.popup,
                        "Streaming is a connection state, not proof of fresh "
                        "spots. Poll/retry plans "
                        "belong to their workers; due work can await "
                        "admission. Coverage and retained "
                        "reports are limited.",
                        UI_TYPE_SMALL, UI_MUTED, 32, 438, 960, 46);
  lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
  button(v.popup, "CLOSE", 350, 516, 324, 52, popup_close, NULL);
  char build[128] = "Spotting polish v2 / 1024 x 600";
#ifdef ESP_PLATFORM
  const esp_partition_t *part = esp_ota_get_running_partition();
  const esp_app_desc_t *app = esp_app_get_description();
  snprintf(
      build, sizeof(build), "Spotting polish v2 / %s / ELF %02x%02x%02x%02x",
      part ? part->label : "unknown slot", app->app_elf_sha256[0],
      app->app_elf_sha256[1], app->app_elf_sha256[2], app->app_elf_sha256[3]);
#endif
  text(v.popup, build, UI_TYPE_SMALL, UI_MUTED, 32, 486, 960, 22);
  footer_render();
}
static void refresh(lv_timer_t *timer) {
  (void)timer;
  if (!v.root)
    return;
  time_t now = time(NULL);
  if (v.clock) {
    char s[20] = "UTC --:--";
    if (now > 1704067200) {
      struct tm t;
      gmtime_r(&now, &t);
      strftime(s, sizeof(s), "UTC %H:%M", &t);
    }
    set(v.clock, s);
  }
  unsigned unread;
  if (ham_alert_service_summary(&unread)) {
    char s[32];
    snprintf(s, sizeof(s), unread > 99 ? "99+" : "%u", unread);
    set(v.alert_label, s);
    if (unread)
      lv_obj_remove_flag(v.alert_label, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(v.alert_label, LV_OBJ_FLAG_HIDDEN);
  }
  if (timer && touching())
    return;
  if (v.popup) {
    if (v.footer_details[0] &&
        spotting_service_view(&v.filter, v.offset, v.tab == 1, NULL, 0, v.view))
      footer_render();
    if (v.waiting &&
        spotting_service_view(&v.filter, 0, false, NULL, 0, v.view)) {
      if (v.view->save_error != ESP_OK && !v.view->saving) {
        v.waiting = false;
        lv_obj_remove_state(v.save, LV_STATE_DISABLED);
      }
      if (v.view->save_error != ESP_OK)
        set(v.editor_status, "Save not confirmed / storage unavailable. Cancel "
                             "keeps prior committed rules.");
      sp_watch_t saved;
      if (!v.view->saving && v.view->save_error == ESP_OK &&
          spotting_service_watch_find(v.draft.call, v.draft.base, &saved) &&
          saved.revision > v.draft.revision) {
        v.waiting = false;
        popup_close(NULL);
      }
    }
    return;
  }
  uint32_t revision;
  if (timer && spotting_service_revision(&revision) &&
      revision == v.last_revision && now == v.last_age)
    return;
  if (!spotting_service_view(&v.filter, v.offset, v.tab == 1,
                             v.paused && v.tab != 1 ? v.frozen : NULL,
                             v.frozen_count, v.view))
    return;
  char s[256];
  footer_render();
  for (unsigned i = 0; i < 3; i++)
    accent(v.tabs[i], v.tab == i);
  if (v.tab == 1 || v.tab == 2)
    lv_obj_add_state(v.pause, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(v.pause, LV_STATE_DISABLED);
  for (unsigned i = 0; i < 4; i++) {
    if (v.tab == 1)
      lv_obj_add_state(v.filters[i], LV_STATE_DISABLED);
    else
      lv_obj_remove_state(v.filters[i], LV_STATE_DISABLED);
  }
  snprintf(s, sizeof(s), "Bands: %s",
           v.filter.bands == SP_ALL_BANDS ? "All" : "Selected");
  set(lv_obj_get_child(v.filters[0], 0), s);
  snprintf(s, sizeof(s), "Modes: %s",
           v.filter.modes == SP_ALL_MODES ? "All" : "Selected");
  set(lv_obj_get_child(v.filters[1], 0), s);
  snprintf(s, sizeof(s), "Sources: %s",
           v.filter.sources == SP_ALL_SOURCES ? "All" : "Selected");
  set(lv_obj_get_child(v.filters[2], 0), s);
  snprintf(s, sizeof(s), "Age: %u min", v.filter.age_minutes);
  set(lv_obj_get_child(v.filters[3], 0), s);
  if (v.tab == 1)
    snprintf(s, sizeof(s), "%u WATCHES / 64", v.view->watches);
  else
    snprintf(s, sizeof(s), "Recent spots / %u", v.view->matched);
  set(v.list_title, s);
  snprintf(s, sizeof(s), "%u / %u",
           v.view->matched ? v.offset / SP_PAGE_ROWS + 1 : 0,
           (v.view->matched + SP_PAGE_ROWS - 1) / SP_PAGE_ROWS);
  set(v.page_number, s);
  if (v.paused)
    snprintf(s, sizeof(s), "RESUME +%lu",
             (unsigned long)(v.view->accepted - v.paused_at));
  else
    snprintf(s, sizeof(s), "PAUSE");
  set(lv_obj_get_child(v.pause, 0), s);
  const char *headings[2][6] = {
      {"CALLSIGN", "COUNTRY*", "MHz", "MODE", "SOURCE", "AGE"},
      {"CALLSIGN", "MATCH", "WATCH", "ALERTS", "LAST MATCH", ""}};
  const int spots_x[] = {48, 168, 310, 405, 468, 560};
  const int spots_w[] = {116, 138, 91, 59, 88, 76};
  const int watches_x[] = {48, 232, 350, 438, 548, 636};
  const int watches_w[] = {180, 116, 84, 108, 88, 1};
  for (unsigned j = 0; j < 6; j++) {
    int x = v.tab == 1 ? watches_x[j] : spots_x[j];
    int w = v.tab == 1 ? watches_w[j] : spots_w[j];
    set(v.headers[j], headings[v.tab == 1][j]);
    lv_obj_set_x(v.headers[j], x);
    lv_obj_set_width(v.headers[j], w);
    for (unsigned i = 0; i < 6; i++) {
      lv_obj_set_x(v.cells[i][j], x);
      lv_obj_set_width(v.cells[i][j], w);
    }
  }
  if (v.tab == 0)
    lv_obj_remove_flag(v.country_note, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(v.country_note, LV_OBJ_FLAG_HIDDEN);
  if (v.tab != 2) {
    lv_obj_remove_flag(v.list_title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v.pause, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v.previous, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v.page_number, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v.next, LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < 6; i++)
      lv_obj_remove_flag(v.headers[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.map, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.map_detail_status, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.map_empty, LV_OBJ_FLAG_HIDDEN);
    set(v.counts, "");
    for (unsigned i = 0; i < 6; i++) {
      bool show = i < v.view->rows;
      if (show)
        lv_obj_remove_flag(v.rows[i], LV_OBJ_FLAG_HIDDEN);
      else
        lv_obj_add_flag(v.rows[i], LV_OBJ_FLAG_HIDDEN);
      if (!show)
        continue;
      if (v.tab == 1) {
        const sp_watch_t *w = v.view->watch_rows + i;
        v.payload[i].id = w->id;
        set(v.cells[i][0], w->call);
        ui_text_fit(v.cells[i][0], UI_TYPE_SECTION);
        set(v.cells[i][1], w->base ? "Base call" : "Exact full");
        set(v.cells[i][2], w->enabled ? "Enabled" : "Paused");
        set(v.cells[i][3], w->notify ? "Notify on" : "Saved only");
        if (v.view->last_valid[i])
          age(v.view->last + i, s, sizeof(s));
        else
          snprintf(s, sizeof(s), "Never seen");
        set(v.cells[i][4], s);
        set(v.cells[i][5], "");
      } else {
        const sp_report_t *p = v.view->reports + i;
        v.payload[i].id = p->id;
        set(v.cells[i][0], p->call[0] ? p->call : "Expired");
        ui_text_fit(v.cells[i][0], UI_TYPE_SECTION);
        snprintf(s, sizeof(s), "%.4f", p->hz / 1000000.);
        set(v.cells[i][2], p->call[0] ? s : "--");
        const char *country = spotting_country_estimate(p->call);
        set(v.cells[i][1], country[0] ? country : "--");
        set(v.cells[i][3], sp_mode_name(p->mode));
        set(v.cells[i][4], spotting_source_name(p->source));
        age(p, s, sizeof(s));
        set(v.cells[i][5], s);
        if (p->id == v.selected.id && p->call[0])
          v.selected = *p;
      }
      ui_text_fit(v.cells[i][2], UI_TYPE_BODY);
      ui_text_fit(v.cells[i][3], UI_TYPE_BODY);
      for (unsigned j = 1; j < 6; j++)
        lv_obj_set_style_text_color(
            v.cells[i][j],
            lv_color_hex(v.tab != 1 && (j == 2 || j == 3) ? UI_MINT : UI_MUTED),
            0);
      lv_obj_set_style_bg_color(
          v.rows[i],
          lv_color_hex(v.tab != 1 && v.view->reports[i].id == v.selected.id
                           ? UI_SELECTED_SURFACE
                       : i % 2 ? UI_INNER_SURFACE
                               : UI_PANEL_SURFACE),
          0);
      lv_obj_set_style_border_opa(
          v.rows[i],
          v.tab == 0 && v.view->reports[i].id == v.selected.id ? LV_OPA_COVER
                                                               : LV_OPA_TRANSP,
          0);
      lv_obj_invalidate(v.stars[i]);
    }
    set(v.empty,
        v.view->rows ? ""
        : v.tab == 1
            ? (v.filter.search[0] ? "No saved watch matches this search."
                                  : "No saved watches. Save a callsign even "
                                    "with no matching reports.")
            : "No matching reports in this window / source coverage. Not an "
              "off-air indication.");
  } else {
    lv_obj_add_flag(v.list_title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.pause, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.previous, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.page_number, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v.next, LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < 6; i++)
      lv_obj_add_flag(v.headers[i], LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < 6; i++)
      lv_obj_add_flag(v.rows[i], LV_OBJ_FLAG_HIDDEN);
    set(v.empty, "");
    lv_obj_remove_flag(v.map, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v.map_detail_status, LV_OBJ_FLAG_HIDDEN);
    sharp_map_set(v.sharp, 0, 0, 624. / 575, 312. / 287);
    v.map_count = spotting_service_map(&v.filter, v.map_reports, 64);
    snprintf(s, sizeof(s), "%u REPORTED LOCATIONS / MAX 64", v.map_count);
    set(v.counts, s);
    if (v.map_count)
      lv_obj_add_flag(v.map_empty, LV_OBJ_FLAG_HIDDEN);
    else {
      set(v.map_empty,
          "NO REPORTED COORDINATES\nReports remain in Spots.\nGrid centres and "
          "park locations are labelled when available.");
      lv_obj_remove_flag(v.map_empty, LV_OBJ_FLAG_HIDDEN);
    }
    if (v.view->revision != v.last_revision || now % 5 == 0)
      lv_obj_invalidate(v.map);
  }
  if (v.offset == 0)
    lv_obj_add_state(v.previous, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(v.previous, LV_STATE_DISABLED);
  if (v.offset + 6 >= v.view->matched)
    lv_obj_add_state(v.next, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(v.next, LV_STATE_DISABLED);
  unsigned max = 1;
  for (unsigned i = 0; i < 11; i++)
    if (v.view->band_counts[i] > max)
      max = v.view->band_counts[i];
  for (unsigned i = 0; i < 11; i++) {
    snprintf(s, sizeof(s), "%u", v.view->band_counts[i]);
    set(v.band_counts[i], s);
    lv_bar_set_value(v.band_bars[i], v.view->band_counts[i] * 100 / max,
                     LV_ANIM_OFF);
  }
  detail();
  v.last_revision = v.view->revision;
  v.last_age = now;
}
static void deleted(lv_event_t *e) {
  if (lv_event_get_target_obj(e) != v.root)
    return;
  if (v.timer)
    lv_timer_delete(v.timer);
  if (v.popup && lv_obj_is_valid(v.popup))
    lv_obj_delete(v.popup);
  free(v.data);
  memset(&v, 0, sizeof(v));
}
void spotting_panel_create(lv_event_cb_t menu, lv_event_cb_t settings,
                           lv_event_cb_t alerts,
                           void (*contact_fn)(const sp_report_t *),
                           void (*logbook_fn)(const sp_report_t *)) {
#ifdef ESP_PLATFORM
  ESP_LOGI("spotting", "ui_layout=polish-v2-country native=1024x600");
#endif

  memset(&v, 0, sizeof(v));
  v.data = page_alloc(sizeof(page_data_t));
  if (!v.data) {
    lv_obj_t *root = lv_screen_active();
    ui_theme_page(root);
    text(root, "SPOTTING / MEMORY UNAVAILABLE", UI_TYPE_PAGE, UI_TEXT, 32, 80,
         960, 50);
    text(root,
         "Other modules remain available. Reopen Spotting after closing other "
         "views.",
         UI_TYPE_BODY, UI_MUTED, 32, 154, 960, 60);
    button(root, "RF OPERATIONS MENU", 32, 240, 400, 54, menu, NULL);
    button(root, "SETTINGS", 460, 240, 400, 54, settings, NULL);
    return;
  }
  page_data_t *data = v.data;
  v.view = &data->view;
  v.map_reports = data->maps;
  v.frozen = data->frozen;
  v.root = lv_screen_active();
  v.menu = menu;
  v.settings = settings;
  v.alerts = alerts;
  v.open_contact = contact_fn;
  v.open_logbook = logbook_fn;
  sp_filter_default(&v.filter);
  ui_theme_page(v.root);
  lv_obj_set_style_pad_all(v.root, 0, 0);
  lv_obj_clear_flag(v.root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(v.root, deleted, LV_EVENT_DELETE, NULL);
  v.wifi = lv_obj_get_parent(ed_header(v.root, "Spotting", menu, settings));
  lv_obj_t *b = button(v.root, "", 896, 4, 54, 48, alerts, NULL);
  ui_icon(b, UI_ICON_BELL, 10, 10, 28, UI_TEXT);
  v.alert_label = text(b, "", UI_TYPE_SMALL, UI_PAGE_SURFACE, 28, 0, 24, 21);
  lv_obj_set_style_bg_color(v.alert_label, lv_color_hex(UI_AMBER), 0);
  lv_obj_set_style_bg_opa(v.alert_label, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v.alert_label, 11, 0);
  ed_center(v.alert_label);
  v.clock = NULL;

  v.search = lv_textarea_create(v.root);
  lv_obj_set_pos(v.search, 12, 64);
  lv_obj_set_size(v.search, 400, 46);
  ui_theme_control(v.search, 8);
  lv_obj_set_style_text_font(v.search, ui_type_font(UI_TYPE_BODY), 0);
  lv_textarea_set_one_line(v.search, true);
  lv_obj_set_size(v.search, 400, 46);
  lv_textarea_set_max_length(v.search, 19);
  lv_textarea_set_placeholder_text(v.search, "Search callsign...");
  lv_obj_set_style_pad_left(v.search, 42, 0);
  ui_icon(v.root, UI_ICON_SEARCH, 20, 72, 28, UI_ACCENT_BLUE);
  lv_obj_add_event_cb(v.search, search, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(v.search, focus, LV_EVENT_FOCUSED, NULL);
  lv_obj_add_event_cb(v.search, focus, LV_EVENT_PRESSED, NULL);
  button(v.root, "+ WATCH", 422, 64, 98, 46, add_search, NULL);
  const char *tabs[] = {"SPOTS", "WATCHLIST", "MAP"};
  for (unsigned i = 0; i < 3; i++)
    v.tabs[i] = button(v.root, tabs[i], 532 + i * 164, 64, 152, 46, tab,
                       (void *)(uintptr_t)i);
  const char *filters[] = {"Bands: All", "Modes: All", "Sources: All",
                           "Age: 15 min"};
  for (unsigned i = 0; i < 4; i++)
    v.filters[i] = button(v.root, filters[i], 12 + i * 216, 108, 207, 38,
                          filter, (void *)(uintptr_t)i);
  lv_obj_add_event_cb(v.filters[2], source_info, LV_EVENT_LONG_PRESSED, NULL);
  v.body = box(v.root, 12, 151, 650, 327);
  v.right = box(v.root, 674, 151, 338, 327);
  v.list_title =
      text(v.body, "Recent spots", UI_TYPE_PAGE, UI_TEXT, 14, 8, 330, 32);
  v.pause = button(v.root, "PAUSE", 868, 108, 122, 38, pause_list, NULL);
  const int x[] = {48, 168, 310, 405, 468, 560};
  const int widths[] = {116, 138, 91, 59, 88, 76};
  const char *heads[] = {"CALLSIGN", "COUNTRY*", "MHz",
                         "MODE",     "SOURCE",   "AGE"};
  for (unsigned i = 0; i < 6; i++)
    v.headers[i] = text(v.body, heads[i], UI_TYPE_SMALL, UI_MUTED, x[i], 48,
                        widths[i], 24);
  v.country_note = button(v.body, "", 164, 36, 142, 40, country_help, NULL);
  lv_obj_set_style_bg_opa(v.country_note, LV_OPA_TRANSP, 0);
  for (unsigned i = 0; i < 6; i++) {
    v.rows[i] =
        button(v.body, "", 0, 76 + i * 40, 650, 40, select_row, v.payload + i);
    lv_obj_set_style_radius(v.rows[i], 0, 0);
    lv_obj_set_style_border_width(v.rows[i], 2, 0);
    lv_obj_set_style_border_side(v.rows[i], LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_color(v.rows[i], lv_color_hex(UI_MINT), 0);
    lv_obj_set_style_border_opa(v.rows[i], LV_OPA_TRANSP, 0);
    v.payload[i].index = i;
    lv_obj_add_event_cb(v.rows[i], list_gesture, LV_EVENT_GESTURE, NULL);
    lv_obj_remove_flag(v.rows[i], LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(
        v.rows[i], lv_color_hex(i % 2 ? UI_INNER_SURFACE : UI_PANEL_SURFACE),
        0);
    lv_obj_set_style_bg_opa(v.rows[i], LV_OPA_TRANSP, 0);
    editorial_rule(v.rows[i], 1, 39, 648, 1);
    v.stars[i] =
        button(v.rows[i], "", 2, 0, 42, 40, star_row, (void *)(uintptr_t)i);
    lv_obj_set_style_bg_opa(v.stars[i], LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(v.stars[i], star_draw, LV_EVENT_DRAW_MAIN,
                        (void *)(uintptr_t)i);
    for (unsigned j = 0; j < 6; j++)
      v.cells[i][j] = text(v.rows[i], "",
                           j == 0             ? UI_TYPE_SECTION
                           : j == 2 || j == 3 ? UI_TYPE_BODY
                                              : UI_TYPE_CAPTION,
                           j == 0 ? UI_TEXT : UI_MUTED, x[j], j == 0 ? 4 : 8,
                           widths[j], j == 0 ? 32 : 26);
  }
  v.empty = text(v.body, "Waiting for source observations", UI_TYPE_BODY,
                 UI_MUTED, 24, 100, 598, 130);
  lv_label_set_long_mode(v.empty, LV_LABEL_LONG_WRAP);
  v.previous = button(v.body, "<", 354, 4, 44, 42, page, NULL);
  v.page_number = text(v.body, "", UI_TYPE_SMALL, UI_MUTED, 402, 13, 60, 24);
  lv_obj_set_style_text_align(v.page_number, LV_TEXT_ALIGN_CENTER, 0);
  v.next = button(v.body, ">", 466, 4, 44, 42, page, (void *)1);
  v.counts = text(v.body, "", UI_TYPE_SMALL, UI_TEXT, 20, 12, 580, 24);
  v.map = lv_image_create(v.body);
  lv_image_set_src(v.map, world_map_asset());
  lv_image_set_pivot(v.map, 0, 0);
  lv_image_set_scale(v.map, 312);
  lv_obj_set_pos(v.map, 13, 6);
  lv_obj_add_flag(v.map, LV_OBJ_FLAG_CLICKABLE);
  v.sharp = sharp_map_attach(v.map, SHARP_WORLD, 624, 312, LV_EVENT_ALL);
  sharp_map_fallback(v.sharp, v.map);
  lv_obj_add_event_cb(v.map, draw_map, LV_EVENT_DRAW_POST, NULL);
  lv_obj_add_event_cb(v.map, map_select, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_flag(v.map, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(v.counts);
  v.map_detail_status =
      text(v.body, "", UI_TYPE_SMALL, UI_MUTED, 20, 294, 300, 22);
  sharp_map_status_label(v.sharp, v.map_detail_status);
  lv_obj_add_flag(v.map_detail_status, LV_OBJ_FLAG_HIDDEN);
  v.map_empty = text(v.body, "", UI_TYPE_BODY, UI_TEXT, 70, 92, 510, 160);
  lv_label_set_long_mode(v.map_empty, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(v.map_empty, LV_TEXT_ALIGN_CENTER, 0);
  text(v.right, "Selected spot", UI_TYPE_PAGE, UI_TEXT, 14, 8, 310, 30);
  v.detail_call =
      text(v.right, "Select a report", UI_TYPE_HERO, UI_MINT, 14, 37, 310, 61);
  v.detail_country =
      text(v.right, "", UI_TYPE_BODY, UI_MUTED, 14, 101, 310, 25);
  v.detail_frequency =
      text(v.right, "", UI_TYPE_SECTION, UI_AMBER, 14, 130, 310, 34);
  v.detail_reporter =
      text(v.right, "", UI_TYPE_BODY, UI_MUTED, 14, 198, 310, 26);
  v.detail_age = text(v.right, "", UI_TYPE_SMALL, UI_MUTED, 14, 226, 310, 38);
  lv_label_set_long_mode(v.detail_age, LV_LABEL_LONG_WRAP);
  v.detail_comment =
      text(v.right, "", UI_TYPE_SMALL, UI_MUTED, 14, 263, 310, 35);
  lv_label_set_long_mode(v.detail_comment, LV_LABEL_LONG_WRAP);
  v.watch_status =
      text(v.right, "", UI_TYPE_SECTION, UI_MINT, 14, 164, 310, 31);
  v.contact =
      button(v.right, "Contact Lookup", 14, 284, 180, 40, context, NULL);
  lv_obj_set_style_bg_color(v.contact, lv_color_hex(UI_CONTROL_SURFACE), 0);
  lv_obj_set_style_bg_opa(v.contact, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v.contact, 8, 0);
  v.logbook = button(v.right, "Logbook", 206, 284, 118, 40, context, (void *)1);
  lv_obj_set_style_bg_color(v.logbook, lv_color_hex(UI_CONTROL_SURFACE), 0);
  lv_obj_set_style_bg_opa(v.logbook, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v.logbook, 8, 0);
  lv_obj_t *expand = button(v.right, "", 14, 36, 310, 90, expand_detail, NULL);
  lv_obj_set_style_bg_opa(expand, LV_OPA_TRANSP, 0);
  lv_obj_t *strip = box(v.root, 12, 484, 1000, 80);

  for (unsigned i = 0; i < 11; i++) {
    b = button(strip, "", i * 90, 0, 90, 80, band, (void *)(uintptr_t)i);
    lv_obj_t *caption =
        text(b, sp_band_name(i), UI_TYPE_BODY, UI_TEXT, 0, 0, 90, 23);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    v.band_counts[i] = text(b, "0", UI_TYPE_PAGE, UI_TEXT, 0, 26, 90, 36);
    lv_obj_set_style_text_align(v.band_counts[i], LV_TEXT_ALIGN_CENTER, 0);
    v.band_bars[i] = lv_bar_create(b);
    lv_obj_set_pos(v.band_bars[i], 10, 67);
    lv_obj_set_size(v.band_bars[i], 70, 4);
    lv_obj_set_style_bg_color(v.band_bars[i], lv_color_hex(band_color(i)),
                              LV_PART_INDICATOR);
  }
  b = button(v.root, "", 12, 568, 1000, 32, footer_open, NULL);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  v.status =
      text(b, "Sources initializing", UI_TYPE_SMALL, UI_MUTED, 0, 7, 520, 20);
  v.timing = text(b, "Not scheduled", UI_TYPE_SMALL, UI_MUTED, 532, 7, 468, 20);
  lv_obj_set_style_text_align(v.timing, LV_TEXT_ALIGN_RIGHT, 0);
  /* The shared header owns the single rule at y=52. */
  editorial_rule(v.root, 22, 148, 980, 1);
  editorial_rule(v.root, 668, 153, 1, 325);
  editorial_rule(v.root, 22, 481, 980, 1);
  editorial_rule(v.root, 22, 570, 980, 1);
  v.page_keyboard = v.keyboard = keyboard(v.root);
  v.last_revision = UINT32_MAX;
  v.timer = lv_timer_create(refresh, 500, NULL);
  refresh(NULL);
}
void spotting_panel_focus(const sp_report_t *p) {
  if (p && v.root) {
    v.selected = *p;
    v.last_revision = UINT32_MAX;
    refresh(NULL);
  }
}
static struct {
  lv_obj_t *root, *label;
  uint32_t seen;
  uint32_t shown_at;
} notice;
static bool editing(lv_obj_t *root) {
  if (lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN))
    return false;
  if (lv_obj_check_type(root, &lv_keyboard_class))
    return true;
  for (unsigned i = 0; i < lv_obj_get_child_count(root); i++)
    if (editing(lv_obj_get_child(root, i)))
      return true;
  return false;
}
static void notice_deleted(lv_event_t *e) {
  if (lv_event_get_target_obj(e) == notice.root)
    notice.root = notice.label = NULL;
}
void spotting_notice_tick(bool blocked, void (*open)(uint32_t)) {
  (void)open;
  uint32_t now = lv_tick_get();
  if (notice.root && now - notice.shown_at > 5000)
    lv_obj_add_flag(notice.root, LV_OBJ_FLAG_HIDDEN);
  for (unsigned i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
    lv_obj_t *child = lv_obj_get_child(lv_layer_top(), i);
    if (child != notice.root && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN))
      return;
  }
  if (blocked || touching() || editing(lv_screen_active()) ||
      editing(lv_layer_top()))
    return;
  ham_alert_t alert;
  uint32_t revision;
  bool muted;
  if (!ham_alert_service_notification(&revision, &alert, &muted) || !revision ||
      revision == notice.seen)
    return;
  notice.seen = revision;
  if (muted || alert.observed_at <= 0 || time(NULL) - alert.observed_at > 300 ||
      time(NULL) < alert.observed_at)
    return;
  if (!notice.root) {
    notice.root = box(lv_layer_top(), 304, 552, 416, 42);
    lv_obj_set_style_bg_color(notice.root, lv_color_hex(UI_SELECTED_SURFACE),
                              0);
    lv_obj_clear_flag(notice.root,
                      LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_event_cb(notice.root, notice_deleted, LV_EVENT_DELETE, NULL);
    ui_icon(notice.root, UI_ICON_BELL, 8, 5, 30, UI_AMBER);
    notice.label =
        text(notice.root, "", UI_TYPE_CAPTION, UI_TEXT, 46, 9, 362, 28);
  }
  char s[100];
  snprintf(s, sizeof(s), "WATCH MATCH  %s / %s %s", alert.identity, alert.band,
           alert.mode);
  set(notice.label, s);
  lv_obj_remove_flag(notice.root, LV_OBJ_FLAG_HIDDEN);
  notice.shown_at = now;
}
