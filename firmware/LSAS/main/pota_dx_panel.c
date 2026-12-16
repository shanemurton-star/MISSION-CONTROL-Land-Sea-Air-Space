#include "pota_dx_panel.h"
#include "pota_dx_service.h"
#include "editorial_widgets.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define allocate(n, s)                                                         \
  heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define allocate(n, s) calloc(n, s)
#endif
typedef struct {
  lv_obj_t *root, *search, *sort, *left, *right, *footer, *stamp, *keyboard,
      *metrics[3];
  lv_timer_t *timer;
  pd_query_t query;
  pd_view_t view, scratch;
  uint32_t revision, search_at;
  bool fixture;
} panel_t;
static panel_t *ui;
static lv_obj_t *text(lv_obj_t *p, const char *s, int x, int y, int w, int h,
                      ui_type_role_t role, uint32_t color) {
  lv_obj_t *o = ed_text(p, s, role, color, x, y, w, h);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  return o;
}
static lv_obj_t *surface(lv_obj_t *p, int x, int y, int w, int h,
                         uint32_t color) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  ui_theme_surface(o, color, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
static lv_obj_t *button(lv_obj_t *p, const char *s, int x, int y, int w, int h,
                        lv_event_cb_t cb, uintptr_t data) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  ui_theme_control(b, 0);
  lv_obj_t *t = text(b, s, 0, 0, w - 8, 26, UI_TYPE_BODY, UI_TEXT);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(t);
  if (cb)
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, (void *)data);
  return b;
}
static void render(void);
static void request(bool refresh) {
  if (!ui)
    return;
  ui->view.busy = true;
  lv_label_set_text(ui->footer,
                    "Loading entity summary and linked contact history...");
  if (!ui->fixture)
    pota_dx_request(&ui->query, refresh);
}
static void destroyed(lv_event_t *e) {
  panel_t *p = lv_event_get_user_data(e);
  if (lv_event_get_target_obj(e) != p->root)
    return;
  if (p->timer)
    lv_timer_delete(p->timer);
  if (ui == p)
    ui = NULL;
  free(p);
}
static void close_page(lv_event_t *e) {
  (void)e;
  if (ui)
    lv_obj_delete(ui->root);
}
static void close_popup(lv_event_t *e) {
  lv_obj_delete(lv_event_get_user_data(e));
}
static void help(lv_event_t *e) {
  (void)e;
  if (!ui)
    return;
  lv_obj_t *p = surface(ui->root, 70, 108, 884, 388, UI_INNER_SURFACE);
  text(p, "ABOUT THESE RECORDS", 24, 20, 800, 38, UI_TYPE_SECTION, UI_TEXT);
  lv_obj_t *l = text(
      p,
      "Entity and QSO-credit totals come from POTA's credited park statistics. "
      "Hunter DX groups the parks you hunted; Activator DX groups completed "
      "park activations.\n\nThe contact list contains real QRZ-linked POTA "
      "records matched to those park references. It is partial and is not the "
      "official POTA QSO ledger. A contact involving multiple parks appears "
      "once here; its park-credit count remains visible in the "
      "details.\n\nEntity grouping follows the park's POTA entity. No country "
      "is inferred from the other operator's callsign.",
      24, 72, 830, 230, UI_TYPE_BODY, UI_MUTED);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  button(p, "Close", 686, 324, 160, 44, close_popup, (uintptr_t)p);
}
static void refresh(lv_event_t *e) {
  (void)e;
  request(true);
}
static void select_entity(lv_event_t *e) {
  unsigned n = (uintptr_t)lv_event_get_user_data(e);
  if (!ui || ui->view.busy || n >= ui->view.rows)
    return;
  snprintf(ui->query.selected, 80, "%s", ui->view.entity[n].name);
  ui->query.contact_page = 0;
  request(false);
}
static void entity_page(lv_event_t *e) {
  if (!ui || ui->view.busy)
    return;
  bool next = (uintptr_t)lv_event_get_user_data(e);
  ui->query.page = ui->view.page + (next ? 1 : -1);
  ui->query.selected[0] = 0;
  ui->query.contact_page = 0;
  request(false);
}
static void contact_page(lv_event_t *e) {
  if (!ui || ui->view.busy)
    return;
  bool next = (uintptr_t)lv_event_get_user_data(e);
  ui->query.contact_page = ui->view.contacts.page + (next ? 1 : -1);
  request(false);
}
static void contact_detail(lv_event_t *e) {
  unsigned n = (uintptr_t)lv_event_get_user_data(e);
  if (!ui || n >= ui->view.contacts.rows)
    return;
  ph_linked_contact_t record = ui->view.contacts.row[n];
  ph_contact_t *q = &record.qso;
  lv_obj_t *p = surface(ui->root, 72, 98, 880, 420, UI_INNER_SURFACE);
  char s[320];
  text(p, q->call, 28, 20, 700, 50, UI_TYPE_HERO, UI_TEXT);
  text(p, "QRZ-LINKED POTA CONTACT", 28, 77, 760, 28, UI_TYPE_CAPTION, UI_MINT);
  snprintf(s, sizeof(s), "%04u-%02u-%02u   %02u:%02u%s UTC", q->date / 10000,
           q->date / 100 % 100, q->date % 100, q->time / 10000,
           q->time / 100 % 100,
           q->minute_precision ? "" : " (seconds recorded)");
  if (!q->minute_precision)
    snprintf(s, sizeof(s), "%04u-%02u-%02u   %02u:%02u:%02u UTC",
             q->date / 10000, q->date / 100 % 100, q->date % 100,
             q->time / 10000, q->time / 100 % 100, q->time % 100);
  text(p, s, 28, 126, 800, 32, UI_TYPE_BODY, UI_TEXT);
  snprintf(s, sizeof(s), "PARK  %s%s   /   %s", record.park,
           record.park_count > 1 ? " + other matched parks" : "",
           ui->view.selected);
  text(p, s, 28, 172, 800, 34, UI_TYPE_BODY, UI_TEXT);
  snprintf(s, sizeof(s), "BAND  %s     MODE  %s%s%s", q->band, q->mode,
           q->submode[0] ? " / " : "", q->submode);
  text(p, s, 28, 218, 800, 34, UI_TYPE_BODY, UI_TEXT);
  snprintf(s, sizeof(s), "SENT  %s     RECEIVED  %s     PARK CREDITS  %u",
           q->sent[0] ? q->sent : "--", q->received[0] ? q->received : "--",
           record.park_count);
  text(p, s, 28, 264, 800, 32, UI_TYPE_BODY, UI_TEXT);
  text(p, "Linked local history / not a complete official POTA QSO ledger", 28,
       313, 800, 27, UI_TYPE_CAPTION, UI_MUTED);
  button(p, "Close", 680, 356, 160, 44, close_popup, (uintptr_t)p);
}
static void render(void) {
  if (!ui)
    return;
  pd_view_t *v = &ui->view;
  char s[192];
  unsigned values[] = {v->entities, v->parks, v->qsos};
  for (unsigned i = 0; i < 3; i++) {
    if (v->loaded)
      snprintf(s, sizeof(s), "%u", values[i]);
    else
      snprintf(s, sizeof(s), "--");
    lv_label_set_text(ui->metrics[i], s);
  }
  if (v->updated) {
    time_t at = v->updated;
    struct tm t;
    gmtime_r(&at, &t);
    snprintf(s, sizeof(s),
             "OFFICIAL POTA / UPDATED %04d-%02d-%02d %02d:%02d UTC%s",
             t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
             v->stale ? " / CACHED" : "");
  } else
    snprintf(s, sizeof(s),
             "OFFICIAL POTA PARK SUMMARY / QRZ-LINKED CONTACT DETAILS");
  lv_label_set_text(ui->stamp, s);
  lv_obj_clean(ui->left);
  lv_obj_clean(ui->right);
  text(ui->left, "DX ENTITY", 16, 12, 224, 26, UI_TYPE_CAPTION, UI_MUTED);
  lv_obj_t *l = text(ui->left, "QSO CREDITS", 253, 12, 126, 26, UI_TYPE_CAPTION,
                     UI_MUTED);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
  for (unsigned i = 0; i < v->rows; i++) {
    pd_entity_t *r = &v->entity[i];
    lv_obj_t *b =
        button(ui->left, "", 8, 46 + i * 52, 382, 48, select_entity, i);
    lv_obj_set_style_bg_color(b,
                              lv_color_hex(!strcmp(r->name, v->selected)
                                               ? UI_SELECTED_SURFACE
                                               : UI_INNER_SURFACE),
                              0);
    text(b, r->name, 10, 1, 255, 25, UI_TYPE_BODY, UI_TEXT);
    snprintf(s, sizeof(s), "%u park%s", r->parks, r->parks == 1 ? "" : "s");
    text(b, s, 10, 26, 240, 20, UI_TYPE_SMALL, UI_MUTED);
    snprintf(s, sizeof(s), "%u", r->qsos);
    l = text(b, s, 270, 10, 96, 28, UI_TYPE_BODY, UI_MINT);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
  }
  if (!v->rows) {
    l = text(ui->left,
             v->busy     ? "Loading official entities..."
             : v->loaded ? "No matching credited entities"
                         : "Official entity details are not loaded.\nUse "
                           "Refresh or check POTA Account in Settings.",
             18, 75, 360, 155, UI_TYPE_BODY, UI_MUTED);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
  lv_obj_t *b = button(ui->left, "Prev", 16, 314, 82, 44, entity_page, 0);
  if (v->busy || !v->page)
    lv_obj_add_state(b, LV_STATE_DISABLED);
  snprintf(s, sizeof(s), "%u-%u / %u", v->rows ? v->page * PD_PAGE + 1 : 0,
           v->page * PD_PAGE + v->rows, v->matched);
  l = text(ui->left, s, 105, 323, 180, 24, UI_TYPE_CAPTION, UI_MUTED);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  b = button(ui->left, "Next", 302, 314, 82, 44, entity_page, 1);
  if (v->busy || (v->page + 1) * PD_PAGE >= v->matched)
    lv_obj_add_state(b, LV_STATE_DISABLED);
  text(ui->right, v->selected[0] ? v->selected : "CONTACT HISTORY", 16, 10, 552,
       33, UI_TYPE_SECTION, UI_TEXT);
  if (v->contacts.available)
    snprintf(s, sizeof(s), "POTA %u credits / QRZ %u linked QSOs (partial)",
             v->selection.qsos, v->contacts.total);
  else
    snprintf(s, sizeof(s),
             v->contacts.failed ? "Linked history is unavailable or busy; retry"
                                : "QRZ-linked POTA records / partial history");
  text(ui->right, s, 16, 42, 552, 22, UI_TYPE_CAPTION, UI_MUTED);
  const char *heads[] = {"CALLSIGN", "UTC", "PARK", "BAND", "MODE"};
  int xs[] = {16, 138, 286, 398, 460}, ws[] = {116, 140, 108, 54, 108};
  for (unsigned i = 0; i < 5; i++)
    text(ui->right, heads[i], xs[i], 68, ws[i], 20, UI_TYPE_SMALL, UI_MUTED);
  for (unsigned i = 0; i < v->contacts.rows; i++) {
    ph_linked_contact_t *r = &v->contacts.row[i];
    ph_contact_t *q = &r->qso;
    b = button(ui->right, "", 8, 90 + i * 44, 574, 44, contact_detail, i);
    lv_obj_set_style_bg_color(
        b, lv_color_hex(i % 2 ? UI_CONTROL_SURFACE : UI_INNER_SURFACE), 0);
    text(b, q->call, 8, 10, 116, 25, UI_TYPE_TABLE, UI_TEXT);
    snprintf(s, sizeof(s), "%04u-%02u-%02u", q->date / 10000,
             q->date / 100 % 100, q->date % 100);
    text(b, s, 130, 3, 140, 19, UI_TYPE_SMALL, UI_MUTED);
    if (q->minute_precision)
      snprintf(s, sizeof(s), "%02u:%02u", q->time / 10000, q->time / 100 % 100);
    else
      snprintf(s, sizeof(s), "%02u:%02u:%02u", q->time / 10000,
               q->time / 100 % 100, q->time % 100);
    text(b, s, 130, 22, 140, 21, UI_TYPE_CAPTION, UI_TEXT);
    text(b, r->park, 278, 10, 108, 25, UI_TYPE_TABLE, UI_TEXT);
    text(b, q->band, 390, 10, 54, 25, UI_TYPE_TABLE, UI_TEXT);
    text(b, q->submode[0] ? q->submode : q->mode, 452, 10, 108, 25,
         UI_TYPE_TABLE, UI_TEXT);
  }
  if (!v->contacts.rows) {
    l = text(ui->right,
             "Individual official QSO records are not supplied by park totals. "
             "Real QRZ-linked contacts appear here when their park references "
             "match this entity.\n\nNo ADIF upload is required.",
             16, 126, 546, 170, UI_TYPE_BODY, UI_MUTED);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
  b = button(ui->right, "Prev", 16, 314, 82, 44, contact_page, 0);
  if (v->busy || !v->contacts.page)
    lv_obj_add_state(b, LV_STATE_DISABLED);
  snprintf(s, sizeof(s), "%u-%u / %u linked",
           v->contacts.rows ? v->contacts.page * PH_LINKED_PAGE + 1 : 0,
           v->contacts.page * PH_LINKED_PAGE + v->contacts.rows,
           v->contacts.total);
  if (!v->contacts.available)
    snprintf(s, sizeof(s), "Linked records not loaded");
  l = text(ui->right, s, 111, 323, 348, 24, UI_TYPE_CAPTION, UI_MUTED);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  b = button(ui->right, "Next", 492, 314, 82, 44, contact_page, 1);
  if (v->busy || (v->contacts.page + 1) * PH_LINKED_PAGE >= v->contacts.total)
    lv_obj_add_state(b, LV_STATE_DISABLED);
  lv_label_set_text(ui->footer,
                    v->busy ? "Loading entity summary and linked contacts..."
                    : v->message[0]
                        ? v->message
                        : "POTA totals / QRZ-linked contacts are partial");
  lv_obj_set_style_text_color(ui->footer,
                              lv_color_hex(v->failed ? UI_AMBER : UI_MUTED), 0);
}
static void search_changed(lv_event_t *e) {
  (void)e;
  if (ui)
    ui->search_at = lv_tick_get() + 1;
}
static void keyboard_hide(lv_event_t *e) {
  (void)e;
  if (ui)
    lv_obj_add_flag(ui->keyboard, LV_OBJ_FLAG_HIDDEN);
}
static void search_focus(lv_event_t *e) {
  (void)e;
  if (!ui)
    return;
  lv_keyboard_set_textarea(ui->keyboard, ui->search);
  lv_obj_remove_flag(ui->keyboard, LV_OBJ_FLAG_HIDDEN);
}
static void sort_changed(lv_event_t *e) {
  (void)e;
  if (!ui)
    return;
  ui->query.sort = lv_dropdown_get_selected(ui->sort);
  ui->query.page = ui->query.contact_page = 0;
  request(false);
}
static void tick(lv_timer_t *t) {
  (void)t;
  if (!ui)
    return;
  if (ui->search_at && lv_tick_elaps(ui->search_at - 1) > 650) {
    ui->search_at = 0;
    snprintf(ui->query.search, 80, "%s", lv_textarea_get_text(ui->search));
    ui->query.page = ui->query.contact_page = 0;
    ui->query.selected[0] = 0;
    request(false);
  }
  if (!ui->fixture && pota_dx_copy(&ui->scratch) &&
      ui->scratch.revision != ui->revision &&
      !strcmp(ui->scratch.station, ui->query.station) &&
      ui->scratch.role == ui->query.role) {
    ui->view = ui->scratch;
    ui->revision = ui->view.revision;
    render();
  }
  if (!ui->fixture && pota_dx_retry_due(&ui->view)) {
    bool remote = ui->view.retry_network;
    ui->view.retry_us = 0;
    request(remote);
  }
}
void pota_dx_panel_show(const pd_query_t *q, const pd_view_t *v,
                        lv_event_cb_t settings) {
  if (!q)
    return;
  if (ui)
    lv_obj_delete(ui->root);
  ui = allocate(1, sizeof(*ui));
  if (!ui)
    return;
  ui->query = *q;
  ui->fixture = v != NULL;
  if (v)
    ui->view = *v;
  ui->root = surface(lv_layer_top(), 0, 0, 1024, 600, UI_PAGE_SURFACE);
  lv_obj_add_event_cb(ui->root, destroyed, LV_EVENT_DELETE, ui);
  ed_page(ui->root);
  lv_obj_t *wifi=ed_header(ui->root,q->role==PH_HUNTED?"Hunter DX":"Activator DX",NULL,settings);lv_obj_set_x(lv_obj_get_parent(wifi),910);ed_icon_button(ui->root,UI_ICON_CLOSE,962,5,close_page,NULL);
  const char *names[] = {"DX ENTITIES", "CREDITED PARKS", "POTA QSO CREDITS"};
  for (unsigned i = 0; i < 3; i++) {
    ui_metric_t m = ed_metric(ui->root,22+i*326,61,318,65,names[i],"--","","",i==0?UI_AMBER:UI_TEXT,true);
    if(i)editorial_rule(ui->root,12+i*326,63,1,63);
    ui->metrics[i] = m.value;
  }
  ui->search = lv_textarea_create(ui->root);
  lv_obj_set_pos(ui->search, 12, 163);
  lv_obj_set_size(ui->search, 392, 44);
  ui_theme_control(ui->search, 8);
  lv_obj_set_style_text_font(ui->search, ui_type_font(UI_TYPE_BODY), 0);
  lv_textarea_set_one_line(ui->search, true);
  lv_textarea_set_max_length(ui->search, 79);
  lv_textarea_set_placeholder_text(ui->search, "Search DX entity...");
  lv_textarea_set_text(ui->search, q->search);
  lv_obj_add_event_cb(ui->search, search_changed, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ui->search, search_focus, LV_EVENT_FOCUSED, NULL);
  lv_obj_add_event_cb(ui->search, search_focus, LV_EVENT_CLICKED, NULL);
  ui->sort = lv_dropdown_create(ui->root);
  lv_obj_set_pos(ui->sort, 420, 163);
  lv_obj_set_size(ui->sort, 238, 44);
  ui_theme_control(ui->sort, 8);
  lv_obj_set_style_text_font(ui->sort, ui_type_font(UI_TYPE_BODY), 0);
  lv_dropdown_set_options(ui->sort, "Entity A-Z\nMost QSO credits\nMost parks");
  lv_dropdown_set_selected(ui->sort, q->sort);
  lv_obj_add_event_cb(ui->sort, sort_changed, LV_EVENT_VALUE_CHANGED, NULL);
  button(ui->root, "Refresh", 764, 163, 160, 44, refresh, 0);
  button(ui->root, "?", 940, 163, 64, 44, help, 0);
  ui->left = surface(ui->root, 12, 208, 398, 358, UI_PANEL_SURFACE);
  ui->right = surface(ui->root, 422, 208, 590, 358, UI_PANEL_SURFACE);
  editorial_rule(ui->root,22,132,980,1);editorial_rule(ui->root,412,216,1,343);editorial_rule(ui->root,22,571,980,1);
  ui->stamp = text(ui->root, "",22,136,980,25,UI_TYPE_SMALL,UI_MUTED);
  lv_obj_set_style_text_align(ui->stamp, LV_TEXT_ALIGN_CENTER, 0);
  ui->footer = text(ui->root, "", 16, 574, 992, 24, UI_TYPE_SMALL, UI_MUTED);
  ui->keyboard = lv_keyboard_create(ui->root);
  lv_obj_set_align(ui->keyboard, LV_ALIGN_TOP_LEFT);
  lv_obj_set_pos(ui->keyboard, 12, 348);
  lv_obj_set_size(ui->keyboard, 1000, 240);
  lv_obj_add_event_cb(ui->keyboard, keyboard_hide, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(ui->keyboard, keyboard_hide, LV_EVENT_CANCEL, NULL);
  lv_obj_add_flag(ui->keyboard, LV_OBJ_FLAG_HIDDEN);
  render();
  ui->timer = lv_timer_create(tick, 150, NULL);
  if (!v)
    request(false);
}
void pota_dx_open(const char *station, ph_role_t role, lv_event_cb_t settings) {
  pd_query_t q = {.role = role};
  snprintf(q.station, 20, "%s", station);
  pota_dx_panel_show(&q, NULL, settings);
}
