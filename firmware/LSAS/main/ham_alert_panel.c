#include "ham_alert_panel.h"
#include "editorial_widgets.h"
#include "ui_icons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void (*open_spotting)(uint32_t);
void ham_alert_panel_set_spotting(void (*open)(uint32_t)) {
  open_spotting = open;
}

static struct {
  lv_obj_t *root, *list, *status, *rows[HAM_ALERT_MAX], *labels[HAM_ALERT_MAX];
  lv_obj_t *identity, *kind, *context, *evidence, *open, *dismiss_one;
  lv_obj_t *row_calls[HAM_ALERT_MAX], *row_context[HAM_ALERT_MAX],
      *row_age[HAM_ALERT_MAX], *unread, *rules_status, *archive_status;
  ham_alert_t selected;
  bool has_selection;
  lv_timer_t *timer;
  ham_alert_result_t *result;
  void (*route)(ham_alert_kind_t, const char *);
} ui;
static struct {
  lv_obj_t *root, *status, *keyboard, *scroll, *call, *radius, *dwell,
      *cooldown, *start, *end;
  ham_alert_config_t draft;
} form;
static void manage_watches(lv_event_t *e) {
  (void)e;
  if (open_spotting) {
    if (form.root)
      lv_obj_delete(form.root);
    open_spotting(0);
  }
}
static lv_obj_t *button(lv_obj_t *p, const char *name, int x, int y, int w,
                        lv_event_cb_t cb, void *data) {
  lv_obj_t *b = ed_button(p, name, x, y, w, 46, cb, data);
  return b;
}
static void deleted(lv_event_t *e) {
  if (lv_event_get_target_obj(e) == ui.root) {
    if (ui.timer)
      lv_timer_delete(ui.timer);
    ui.timer = NULL;
    ui.root = NULL;
    lv_free(ui.result);
    ui.result = NULL;
  }
}
static void close_panel(lv_event_t *e) {
  (void)e;
  if (ui.root)
    lv_obj_delete(ui.root);
}
static const char *names[] = {"UNLOGGED GRID",    "WATCHED CALL",
                              "POTA ACTIVITY",    "SOLAR CHANGE",
                              "FAVORITE ARRIVAL", "FAVORITE DEPARTURE"};
static void route(lv_event_t *e) {
  ham_alert_t *a = lv_event_get_user_data(e);
  ham_alert_t copy = *a;
  void (*open)(ham_alert_kind_t, const char *) = ui.route;
  if (ui.root)
    lv_obj_delete(ui.root);
  if (copy.kind == HAM_ALERT_WATCHED && open_spotting)
    open_spotting(copy.id);
  else if (open)
    open(copy.kind, copy.identity);
}
static void dismiss(lv_event_t *e) {
  uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
  ham_alert_service_mark(id, true);
  if (!id && ui.has_selection) {
    ui.has_selection = false;
    lv_label_set_text(ui.identity, "Select an alert");
    lv_label_set_text(ui.kind, "");
    lv_label_set_text(ui.context, "");
    lv_label_set_text(ui.evidence, "");
    lv_obj_add_state(ui.open, LV_STATE_DISABLED);
    lv_obj_add_state(ui.dismiss_one, LV_STATE_DISABLED);
  }
}
static void entry(lv_event_t *e) {
  uint32_t id =
      (uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
  const ham_alert_t *a = NULL;
  for (unsigned i = 0; i < ui.result->state.count; i++)
    if (ui.result->state.entries[i].id == id &&
        !ui.result->state.entries[i].dismissed) {
      a = &ui.result->state.entries[i];
      break;
    }
  if (!a)
    return;
  ui.selected = *a;
  ui.has_selection = true;
  ham_alert_service_mark(id, false);
  lv_label_set_text(ui.identity, a->identity);
  ed_identity(ui.identity);
  lv_label_set_text(ui.kind, names[a->kind]);
  lv_label_set_text(ui.context, a->context);
  char text[240];
  snprintf(
      text, sizeof(text), "%s · %s\nObserved %lld min ago", a->band, a->mode,
      (long long)((time(NULL) > a->observed_at ? time(NULL) - a->observed_at
                                               : 0) /
                  60));
  lv_label_set_text(ui.evidence, text);
  lv_obj_remove_state(ui.open, LV_STATE_DISABLED);
  lv_obj_remove_state(ui.dismiss_one, LV_STATE_DISABLED);
}
static void dismiss_selected(lv_event_t *e) {
  (void)e;
  if (ui.has_selection) {
    ham_alert_service_mark(ui.selected.id, true);
    ui.has_selection = false;
    lv_label_set_text(ui.identity, "Select an alert");
    lv_label_set_text(ui.context, "");
    lv_label_set_text(ui.kind, "");
    lv_label_set_text(ui.evidence, "");
    lv_obj_add_state(ui.open, LV_STATE_DISABLED);
    lv_obj_add_state(ui.dismiss_one, LV_STATE_DISABLED);
  }
}
static void tick(lv_timer_t *t) {
  (void)t;
  if (!ui.root || lv_obj_is_scrolling(ui.list))
    return;
  for (lv_indev_t *input = lv_indev_get_next(NULL); input;
       input = lv_indev_get_next(input))
    if (lv_indev_get_state(input) == LV_INDEV_STATE_PRESSED)
      return;
  if (!ham_alert_service_copy(ui.result))
    return;
  char s[360];
  snprintf(s, sizeof(s), "%u unread · %s · %s",
           ham_alert_unread(&ui.result->state),
           ui.result->inbox_available ? "SD saved" : "RAM / SD unavailable",
           ui.result->saving                 ? "Saving"
           : ui.result->save_error != ESP_OK ? "Save failed / Retry Rules"
           : ui.result->preferences_saved    ? "Rules saved"
                                             : "Default rules");
  char number[32];
  snprintf(number, sizeof(number), "%u", ham_alert_unread(&ui.result->state));
  lv_label_set_text(ui.unread, number);
  lv_label_set_text(ui.rules_status,
                    ui.result->saving                 ? "Saving rules"
                    : ui.result->save_error != ESP_OK ? "Rules save failed"
                    : ui.result->preferences_saved    ? "Rules saved"
                                                      : "Default rules");
  lv_label_set_text(ui.archive_status,
                    ui.result->inbox_available
                        ? "Archive on SD"
                        : "Archive RAM-only / SD unavailable");
  if (strcmp(lv_label_get_text(ui.status), s))
    lv_label_set_text(ui.status, s);
  unsigned n = 0;
  for (unsigned i = 0; i < ui.result->state.count && i < HAM_ALERT_MAX; i++) {
    ham_alert_t *a = &ui.result->state.entries[i];
    if (a->dismissed)
      continue;
    lv_obj_t *r = ui.rows[n];
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(r, (void *)(uintptr_t)a->id);
    lv_obj_set_size(ui.labels[n], 400, 25);
    lv_obj_remove_flag(ui.row_calls[n], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(ui.row_context[n], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(ui.row_age[n], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(ui.labels[n], names[a->kind]);
    lv_label_set_text(ui.row_calls[n], a->identity);
    snprintf(s, sizeof(s), "%s · %s", a->band, a->mode);
    lv_label_set_text(ui.row_context[n], s);
    snprintf(
        s, sizeof(s), "%lld min ago",
        (long long)((time(NULL) > a->observed_at ? time(NULL) - a->observed_at
                                                 : 0) /
                    60));
    lv_label_set_text(ui.row_age[n], s);
    lv_obj_set_pos(r, 0, n * 110);
    lv_obj_set_style_border_opa(r,
                                ui.has_selection && ui.selected.id == a->id
                                    ? LV_OPA_COVER
                                    : LV_OPA_TRANSP,
                                0);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_HIDDEN);
    n++;
  }
  for (unsigned i = n; i < HAM_ALERT_MAX; i++)
    lv_obj_add_flag(ui.rows[i], LV_OBJ_FLAG_HIDDEN);
  if (!n)
    lv_label_set_text(
        ui.labels[0],
        "No eligible observations. Configure rules to begin watching.\nSources "
        "must be running; stale or missing data never generates an alert.");
  if (!n) {
    lv_obj_remove_flag(ui.rows[0], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(ui.rows[0], NULL);
    lv_obj_set_size(ui.labels[0], 400, 100);
    lv_label_set_long_mode(ui.labels[0], LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(ui.row_calls[0], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui.row_context[0], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui.row_age[0], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(ui.rows[0], LV_OBJ_FLAG_HIDDEN);
  }
}
static void row(lv_event_t *e) { entry(e); }
static void settings(lv_event_t *e) {
  (void)e;
  ham_alert_panel_settings();
}
void ham_alert_panel_open(void (*open)(ham_alert_kind_t, const char *)) {
  if (ui.root)
    return;
  memset(&ui, 0, sizeof(ui));
  ui.result = lv_malloc_zeroed(sizeof(*ui.result));
  if (!ui.result)
    return;
  ui.route = open;
  ui.root = ed_box(lv_layer_top(), 0, 0, 1024, 600);
  ed_page(ui.root);
  lv_obj_add_flag(ui.root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ui.root, deleted, LV_EVENT_DELETE, NULL);
  lv_obj_t *wifi = ed_header(ui.root, "Ham Alerts", NULL, NULL);
  lv_obj_set_x(lv_obj_get_parent(wifi), 910);
  ed_icon_button(ui.root, UI_ICON_CLOSE, 962, 5, close_panel, NULL);
  button(ui.root, "Rules", 780, 5, 120, settings, NULL);
  ui.unread = ed_text(ui.root, "0", UI_TYPE_METRIC, UI_AMBER, 24, 63, 65, 53);
  ed_text(ui.root, "UNREAD", UI_TYPE_BODY, UI_MUTED, 92, 78, 120, 28);
  ui.rules_status = ed_text(ui.root, "Reading rules", UI_TYPE_BODY, UI_MUTED,
                            250, 78, 220, 28);
  ui.archive_status = ed_text(ui.root, "Reading archive", UI_TYPE_BODY,
                              UI_AMBER, 494, 78, 508, 28);
  editorial_rule(ui.root, 22, 116, 980, 1);
  ed_text(ui.root, "Inbox", UI_TYPE_PAGE, UI_TEXT, 24, 127, 450, 39);
  ed_text(ui.root, "Alert details", UI_TYPE_PAGE, UI_TEXT, 514, 127, 488, 39);
  editorial_rule(ui.root, 488, 128, 1, 357);
  ui.list = ed_box(ui.root, 24, 172, 450, 314);
  lv_obj_add_flag(ui.list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(ui.list, LV_DIR_VER);
  for (unsigned i = 0; i < HAM_ALERT_MAX; i++) {
    ui.rows[i] = button(ui.list, "", 0, i * 110, 450, row, NULL);
    lv_obj_set_height(ui.rows[i], 106);
    lv_obj_set_style_border_side(ui.rows[i], LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(ui.rows[i], 3, 0);
    lv_obj_set_style_border_color(ui.rows[i], lv_color_hex(UI_MINT), 0);
    ui.labels[i] = lv_obj_get_child(ui.rows[i], 0);
    lv_obj_set_align(ui.labels[i], LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(ui.labels[i], 38, 1);
    lv_obj_set_size(ui.labels[i], 400, 25);
    lv_obj_set_style_text_align(ui.labels[i], LV_TEXT_ALIGN_LEFT, 0);
    ui.row_calls[i] =
        ed_text(ui.rows[i], "", UI_TYPE_PAGE, UI_TEXT, 38, 29, 240, 39);
    ui.row_context[i] =
        ed_text(ui.rows[i], "", UI_TYPE_BODY, UI_MUTED, 38, 71, 260, 26);
    ui.row_age[i] =
        ed_text(ui.rows[i], "", UI_TYPE_BODY, UI_MUTED, 302, 35, 148, 26);
    lv_obj_set_style_text_align(ui.row_age[i], LV_TEXT_ALIGN_RIGHT, 0);
    editorial_rule(ui.rows[i], 0, 105, 450, 1);
    lv_obj_t *dot = ed_box(ui.rows[i], 4, 8, 14, 14);
    lv_obj_set_style_bg_color(dot, lv_color_hex(UI_MINT), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_flag(ui.rows[i], LV_OBJ_FLAG_HIDDEN);
  }
  ui.identity = ed_text(ui.root, "Select an alert", UI_TYPE_HERO, UI_TEXT, 514,
                        176, 488, 69);
  ui.kind = ed_text(ui.root, "", UI_TYPE_SECTION, UI_MUTED, 514, 250, 488, 35);
  ui.evidence =
      ed_text(ui.root, "", UI_TYPE_SECTION, UI_AMBER, 514, 301, 488, 77);
  lv_label_set_long_mode(ui.evidence, LV_LABEL_LONG_WRAP);
  editorial_rule(ui.root, 514, 392, 488, 1);
  ui.context = ed_text(ui.root, "", UI_TYPE_BODY, UI_MUTED, 514, 405, 488, 52);
  lv_label_set_long_mode(ui.context, LV_LABEL_LONG_WRAP);
  ed_text(ui.root, "A report is not a confirmed contact or guaranteed path.",
          UI_TYPE_SMALL, UI_MUTED, 514, 461, 488, 32);
  editorial_rule(ui.root, 22, 496, 980, 1);
  ui.dismiss_one =
      button(ui.root, "Dismiss selected", 24, 510, 230, dismiss_selected, NULL);
  lv_obj_add_state(ui.dismiss_one, LV_STATE_DISABLED);
  button(ui.root, "Dismiss all", 270, 510, 190, dismiss, NULL);
  ui.open = button(ui.root, "Open source", 800, 507, 202, route, &ui.selected);
  lv_obj_set_style_bg_color(ui.open, lv_color_hex(UI_CONTROL_SURFACE), 0);
  lv_obj_set_style_bg_opa(ui.open, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(ui.open, 12, 0);
  lv_obj_add_state(ui.open, LV_STATE_DISABLED);
  editorial_rule(ui.root, 22, 568, 980, 1);
  ui.status = ed_text(ui.root, "Reading inbox", UI_TYPE_SMALL, UI_MUTED, 24,
                      578, 978, 20);
  ui.timer = lv_timer_create(tick, 1000, NULL);
  tick(NULL);
}
static void form_delete(lv_event_t *e) {
  if (lv_event_get_target_obj(e) == form.root)
    memset(&form, 0, sizeof(form));
}
static void close_form(lv_event_t *e) {
  (void)e;
  if (form.root)
    lv_obj_delete(form.root);
}
static void focus(lv_event_t *e) {
  lv_keyboard_set_textarea(form.keyboard, lv_event_get_target_obj(e));
  lv_obj_remove_flag(form.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_height(form.scroll, 260);
  lv_obj_update_layout(form.root);
  lv_obj_scroll_to_view(lv_event_get_target_obj(e), LV_ANIM_OFF);
}
static void keyboard(lv_event_t *e) {
  (void)e;
  lv_obj_add_flag(form.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_height(form.scroll, 410);
}
static void checkbox(lv_event_t *e) {
  unsigned bit = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  bool on = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
  if (bit < 6) {
    if (on)
      form.draft.rules |= 1U << bit;
    else
      form.draft.rules &= ~(1U << bit);
  } else if (bit == 6)
    form.draft.quiet_hours = on;
  else
    form.draft.sound = on;
}
static void filter(lv_event_t *e) {
  unsigned bit = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  bool on = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
  if (bit < 11) {
    if (on)
      form.draft.bands |= 1U << bit;
    else
      form.draft.bands &= ~(1U << bit);
  } else {
    bit -= 16;
    if (on)
      form.draft.modes |= 1U << bit;
    else
      form.draft.modes &= ~(1U << bit);
  }
}
static lv_obj_t *choice(lv_obj_t *p, const char *label, const char *options,
                        unsigned selected, int y) {
  ui_text(p, label, UI_TYPE_BODY, UI_TEXT, 8, y + 10, 520, 30);
  lv_obj_t *d = lv_dropdown_create(p);
  lv_obj_set_pos(d, 560, y);
  lv_obj_set_size(d, 300, 46);
  lv_obj_set_style_text_font(d, ui_type_font(UI_TYPE_BODY), 0);
  lv_dropdown_set_options(d, options);
  lv_dropdown_set_selected(d, selected);
  return d;
}
static unsigned index_of(unsigned x, const unsigned *v, unsigned n) {
  for (unsigned i = 0; i < n; i++)
    if (x == v[i])
      return i;
  return 0;
}
static const unsigned radii[] = {1, 5, 10, 25, 50, 100, 250, 500, 1000},
                      dwells[] = {30, 60, 120, 300, 600},
                      cooldowns[] = {300, 900, 1800, 3600};
static void save(lv_event_t *e) {
  (void)e;
  snprintf(form.draft.watched_call, sizeof(form.draft.watched_call), "%s",
           lv_textarea_get_text(form.call));
  for (char *c = form.draft.watched_call; *c; c++)
    if (*c >= 'a' && *c <= 'z')
      *c -= 32;
  form.draft.radius_km = radii[lv_dropdown_get_selected(form.radius)];
  form.draft.dwell_seconds = dwells[lv_dropdown_get_selected(form.dwell)];
  form.draft.cooldown_seconds =
      cooldowns[lv_dropdown_get_selected(form.cooldown)];
  form.draft.quiet_start = lv_dropdown_get_selected(form.start);
  form.draft.quiet_end = lv_dropdown_get_selected(form.end);
  esp_err_t r = ham_alert_service_configure(&form.draft);
  lv_label_set_text(
      form.status,
      r == ESP_OK
          ? "Rules queued for save; inbox reports persistence status."
          : "Could not save. Keep at least one band and one mode selected.");
}
void ham_alert_panel_settings(void) {
  if (form.root)
    return;
  ham_alert_config_t config;
  if (!ham_alert_service_get_config(&config))
    return;
  memset(&form, 0, sizeof(form));
  form.draft = config;
  form.root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(form.root);
  lv_obj_set_size(form.root, 1024, 600);
  lv_obj_add_flag(form.root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(form.root, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_set_style_bg_opa(form.root, LV_OPA_COVER, 0);
  lv_obj_add_event_cb(form.root, form_delete, LV_EVENT_DELETE, NULL);
  ui_text(form.root, "HAM ALERT RULES", UI_TYPE_PAGE, UI_TEXT, 28, 18, 680, 50);
  button(form.root, "CLOSE", 844, 16, 150, close_form, NULL);
  lv_obj_t *scroll = lv_obj_create(form.root);
  form.scroll = scroll;
  lv_obj_set_pos(scroll, 20, 80);
  lv_obj_set_size(scroll, 984, 410);
  ui_theme_panel(scroll, 20);
  lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
  for (unsigned i = 0; i < 8; i++) {
    lv_obj_t *c = lv_checkbox_create(scroll);
    lv_obj_set_pos(c, 8, i * 50);
    lv_obj_set_size(c, 870, 44);
    lv_obj_set_style_text_color(c, lv_color_hex(UI_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(c, ui_type_font(UI_TYPE_BODY), LV_PART_MAIN);
    lv_checkbox_set_text(
        c, i < 6    ? names[i]
           : i == 6 ? "Quiet hours / mute Spotting popups and all sound"
                    : "Sound / uses saved panel volume");
    bool on = i < 6    ? (form.draft.rules & (1U << i))
              : i == 6 ? form.draft.quiet_hours
                       : form.draft.sound;
    if (on)
      lv_obj_add_state(c, LV_STATE_CHECKED);
    if (i == 1 && open_spotting)
      lv_obj_add_state(c, LV_STATE_DISABLED);
    lv_obj_add_event_cb(c, checkbox, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)i);
  }
  ui_text(scroll, "WATCHED CALLSIGN", UI_TYPE_BODY, UI_TEXT, 8, 420, 500, 36);
  form.call = lv_textarea_create(scroll);
  lv_obj_set_pos(form.call, 560, 412);
  lv_obj_set_size(form.call, 300, 48);
  lv_obj_set_style_text_font(form.call, ui_type_font(UI_TYPE_BODY), 0);
  lv_textarea_set_one_line(form.call, true);
  lv_textarea_set_max_length(form.call, 19);
  lv_textarea_set_text(form.call, form.draft.watched_call);
  lv_obj_add_event_cb(form.call, focus, LV_EVENT_FOCUSED, NULL);
  if (open_spotting) {
    lv_obj_add_flag(form.call, LV_OBJ_FLAG_HIDDEN);
    button(scroll, "MANAGE SPOTTING WATCHES", 560, 412, 300, manage_watches,
           NULL);
  }
  form.radius = choice(scroll, "Favorite radius / km",
                       "1\n5\n10\n25\n50\n100\n250\n500\n1000",
                       index_of(form.draft.radius_km, radii, 9), 480);
  form.dwell = choice(scroll, "Arrival / departure dwell / seconds",
                      "30\n60\n120\n300\n600",
                      index_of(form.draft.dwell_seconds, dwells, 5), 540);
  form.cooldown =
      choice(scroll, "Alert cooldown / minutes", "5\n15\n30\n60",
             index_of(form.draft.cooldown_seconds, cooldowns, 4), 600);
  const char *hours = "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n"
                      "14\n15\n16\n17\n18\n19\n20\n21\n22\n23";
  form.start = choice(scroll, "Quiet hours start / local", hours,
                      form.draft.quiet_start, 660);
  form.end = choice(scroll, "Quiet hours end / local", hours,
                    form.draft.quiet_end, 720);
  const char *bands[] = {"160m", "80m", "60m", "40m", "30m", "20m",
                         "17m",  "15m", "12m", "10m", "6m"};
  ui_text(scroll, "BANDS / independent of Band Activity selection",
          UI_TYPE_BODY, UI_TEXT, 8, 790, 880, 30);
  for (unsigned i = 0; i < 11; i++) {
    lv_obj_t *b = button(scroll, bands[i], (i % 6) * 148, 830 + (i / 6) * 54,
                         138, NULL, NULL);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
    if (form.draft.bands & (1U << i))
      lv_obj_add_state(b, LV_STATE_CHECKED);
    lv_obj_add_event_cb(b, filter, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)i);
  }
  const char *modes[] = {"FT8", "FT4",  "JS8", "WSPR",
                         "PSK", "RTTY", "CW",  "OTHER"};
  ui_text(scroll, "MODES / PSK and POTA observations", UI_TYPE_BODY, UI_TEXT, 8,
          948, 880, 30);
  for (unsigned i = 0; i < 8; i++) {
    lv_obj_t *b = button(scroll, modes[i], (i % 4) * 220, 990 + (i / 4) * 54,
                         208, NULL, NULL);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
    if (form.draft.modes & (1U << i))
      lv_obj_add_state(b, LV_STATE_CHECKED);
    lv_obj_add_event_cb(b, filter, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)(16 + i));
  }
  ui_text(
      scroll,
      "POTA alerts mean listed activity, not unworked parks.\nAPRS favorites "
      "require fresh positions, dwell and 10% radius hysteresis.\nFeed loss, "
      "expiry and the initial position never mean departure.",
      UI_TYPE_CAPTION, UI_MUTED, 8, 1110, 880, 90);
  form.status =
      ui_text(form.root, "Rules use existing sources; no additional fetches.",
              UI_TYPE_CAPTION, UI_MUTED, 28, 500, 960, 36);
  button(form.root, "SAVE RULES", 28, 544, 230, save, NULL);
  form.keyboard = lv_keyboard_create(form.root);
  lv_obj_set_size(form.keyboard, 1024, 240);
  lv_obj_align(form.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_flag(form.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(form.keyboard, keyboard, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(form.keyboard, keyboard, LV_EVENT_CANCEL, NULL);
}
