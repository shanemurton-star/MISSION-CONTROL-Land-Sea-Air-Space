#include "settings_shell.h"
#include "editorial_widgets.h"
#include "ui_icons.h"
#include "weather_locked_fonts.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void changed(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  if (s->building)
    return;
  settings_draft_t *d = &s->drafts[s->selected];
  lv_obj_t *o = lv_event_get_target_obj(e);
  for (unsigned i = 0; i < 8; i++)
    if (s->fields[i] == o) {
      if (lv_obj_check_type(o, &lv_dropdown_class))
        snprintf(d->values[i], 96, "%u", (unsigned)lv_dropdown_get_selected(o));
      else
        snprintf(d->values[i], 96, "%s", lv_textarea_get_text(o));
      d->dirty = true;
      d->revision++;
      if (s->selected == SET_AIS) {
        unsigned count = 0;
        for (const char *k = d->values[0]; *k; k++)
          if (isxdigit((unsigned char)*k))
            count++;
        char status[128];
        snprintf(status, sizeof(status),
                 "%u/40 key characters / unsaved replacement", count);
        settings_shell_message(s, s->selected, status, false);
      } else
        settings_shell_message(
            s, s->selected,
            "Unsaved draft retained until saved or panel restart", false);
    }
}
static void keyboard_done(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  lv_keyboard_set_textarea(s->keyboard, NULL);
  lv_obj_add_flag(s->keyboard, LV_OBJ_FLAG_HIDDEN);
  for (unsigned i = 0; i < 8; i++)
    if (s->fields[i])
      lv_obj_set_width(s->fields[i], 694);
  lv_obj_set_height(s->pane, 430);
  lv_obj_set_pos(s->save, 798, 510);
  lv_obj_set_width(s->save, 204);
  lv_obj_set_pos(s->status, 290, 512);
  lv_obj_set_size(s->status, 490, 45);
  lv_obj_set_style_text_font(s->status, ui_type_font(UI_TYPE_BODY), 0);
}
static void focus(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  /* A focused field can be tapped again after Done. Do not depend on the
   * short-click event: a deliberate/long touchscreen tap is still an edit. */
  if (lv_keyboard_get_textarea(s->keyboard) == lv_event_get_target_obj(e) &&
      !lv_obj_has_flag(s->keyboard, LV_OBJ_FLAG_HIDDEN))
    return;
  lv_keyboard_set_textarea(s->keyboard, lv_event_get_target_obj(e));
  for (unsigned i = 0; i < 8; i++)
    if (s->fields[i])
      lv_obj_set_width(s->fields[i], 520);
  lv_obj_set_height(s->pane, 246);
  lv_obj_set_pos(s->save, 832, 250);
  lv_obj_set_width(s->save, 170);
  lv_obj_set_pos(s->status, 282, 320);
  lv_obj_set_size(s->status, 720, 28);
  lv_obj_set_style_text_font(s->status, ui_type_font(UI_TYPE_SMALL), 0);
  lv_obj_remove_flag(s->keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s->keyboard);
  lv_obj_update_layout(s->pane);
  lv_obj_scroll_to_view(lv_event_get_target_obj(e), LV_ANIM_OFF);
}
static void menu_event(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  keyboard_done(e);
  if (s->action)
    s->action(0);
}
static void select_event(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  for (unsigned i = 0; i < SET_COUNT; i++)
    if (s->items[i] == lv_event_get_target_obj(e))
      settings_shell_select(s, i);
}
static void save_event(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  if (!s->drafts[s->selected].busy && s->registry[s->selected].save)
    s->registry[s->selected].save(s);
}
static void close_event(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  if (s->close)
    s->close();
}
static void action_event(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  unsigned id =
      (unsigned)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
  if (s->action)
    s->action(id);
}
static void deleted(lv_event_t *e) {
  settings_shell_t *s = lv_event_get_user_data(e);
  if (lv_event_get_target_obj(e) == s->root) {
    if (s->registry && s->registry[s->selected].cleanup)
      s->registry[s->selected].cleanup(s);
    s->root = NULL;
    s->pane = s->status = s->keyboard = s->save = s->menu = NULL;
    memset(s->fields, 0, sizeof(s->fields));
    s->generation++;
  }
}
bool settings_shell_active(const settings_shell_t *s) {
  return s && s->root != NULL;
}
void settings_shell_message(settings_shell_t *s, settings_id_t id,
                            const char *t, bool error) {
  settings_draft_t *d = &s->drafts[id];
  snprintf(d->message, sizeof(d->message), "%s", t);
  d->error = error;
  if (settings_shell_active(s) && s->selected == id && s->status) {
    lv_label_set_text(s->status, t);
    lv_obj_set_style_text_color(s->status,
                                lv_color_hex(error                 ? 0xFF966B
                                             : d->dirty || d->busy ? UI_AMBER
                                                                   : UI_MINT),
                                0);
  }
}
void settings_shell_complete(settings_shell_t *s, settings_id_t id,
                             uint32_t revision, const char *t, bool error) {
  settings_draft_t *d = &s->drafts[id];
  d->busy = false;
  if (!error && d->revision == revision) {
    d->dirty = false;
    d->loaded = false;
  }
  settings_shell_message(s, id,
                         !error && d->revision != revision
                             ? "Earlier draft saved; newer edits remain unsaved"
                             : t,
                         error);
  if (settings_shell_active(s) && s->selected == id) {
    lv_obj_remove_state(s->save, LV_STATE_DISABLED);
    if (!error && !d->dirty)
      settings_shell_select(s, id);
  }
}
void settings_shell_select(settings_shell_t *s, settings_id_t id) {
  if (id >= SET_COUNT)
    return;
  if (s->registry[s->selected].cleanup)
    s->registry[s->selected].cleanup(s);
  s->generation++;
  s->selected = id;
  s->building = true;
  /* The keyboard outlives each category's fields. Detach before deleting its
   * old target, including when a successful save rebuilds this same pane. */
  lv_keyboard_set_textarea(s->keyboard, NULL);
  lv_obj_clean(s->pane);
  memset(s->fields, 0, sizeof(s->fields));
  s->next_y = 0;
  lv_obj_add_flag(s->keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_height(s->pane, 430);
  lv_obj_set_pos(s->save, 798, 510);
  lv_obj_set_width(s->save, 204);
  lv_obj_set_pos(s->status, 290, 512);
  lv_obj_set_size(s->status, 490, 45);
  lv_obj_set_style_text_font(s->status, ui_type_font(UI_TYPE_BODY), 0);
  for (unsigned i = 0; i < SET_COUNT; i++) {
    if (i == id)
      lv_obj_add_state(s->items[i], LV_STATE_CHECKED);
    else
      lv_obj_remove_state(s->items[i], LV_STATE_CHECKED);
  }
  if (s->items[id])
    lv_obj_scroll_to_view(s->items[id], LV_ANIM_OFF);
  char title[80];
  snprintf(title, sizeof(title), "%s", s->registry[id].title);

  ed_text(s->pane, title, UI_TYPE_PAGE, UI_TEXT, 4, 0, 690, 42);
  s->next_y = 70;
  if (id == SET_STATION) {
    ed_text(s->pane,
            "Configure your amateur radio station identity and locator.",
            UI_TYPE_BODY, UI_MUTED, 4, 45, 690, 31);
    s->next_y = 94;
  }
  if (s->registry[id].build)
    s->registry[id].build(s);
  s->drafts[id].loaded = true;
  s->building = false;
  lv_obj_scroll_to_y(s->pane, 0, LV_ANIM_OFF);
  if (s->drafts[id].busy)
    lv_obj_add_state(s->save, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(s->save, LV_STATE_DISABLED);
  settings_shell_message(s, id,
                         s->drafts[id].message[0] ? s->drafts[id].message
                         : s->drafts[id].dirty
                             ? "Unsaved draft retained"
                             : "Review settings; changes apply only after Save",
                         s->drafts[id].error);
}
void settings_shell_field(settings_shell_t *s, unsigned i, const char *caption,
                          bool secret, const char *choices) {
  if (i >= 8)
    return;
  int y = s->next_y;
  s->next_y += 104;
  ui_text(s->pane, caption, UI_TYPE_BODY, UI_MUTED, 8, y, 540, 25);
  lv_obj_t *o =
      choices ? lv_dropdown_create(s->pane) : lv_textarea_create(s->pane);
  s->fields[i] = o;
  lv_obj_set_pos(o, 8, y + 28);
  lv_obj_set_size(o, 694, 52);
  ui_theme_control(o, 4);
  lv_obj_set_style_text_font(o, ui_type_font(UI_TYPE_PAGE), 0);
  lv_obj_set_style_text_color(o, lv_color_hex(UI_AMBER), 0);
  if (choices) {
    lv_dropdown_set_options(o, choices);
    lv_dropdown_set_selected(
        o, (uint32_t)strtoul(s->drafts[s->selected].values[i], NULL, 10));
  } else {
    lv_textarea_set_one_line(o, true);
    lv_obj_set_height(o, 52);
    lv_textarea_set_max_length(o, 95);
    lv_textarea_set_password_mode(o, secret);
    lv_textarea_set_text(o, s->drafts[s->selected].values[i]);
    if (secret)
      lv_textarea_set_placeholder_text(o, "Leave blank to retain saved secret");
    lv_obj_add_event_cb(o, focus, LV_EVENT_FOCUSED, s);
    lv_obj_add_event_cb(o, focus, LV_EVENT_CLICKED, s);
  }
  lv_obj_add_event_cb(o, changed, LV_EVENT_VALUE_CHANGED, s);
}
void settings_shell_note(settings_shell_t *s, const char *text,
                         uint32_t color) {
  lv_obj_t *o =
      ui_text(s->pane, text, UI_TYPE_CAPTION, color, 8, s->next_y, 674, 0);
  lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
  lv_obj_update_layout(o);
  s->next_y += lv_obj_get_height(o) + 22;
}
void settings_shell_action(settings_shell_t *s, const char *text,
                           unsigned action) {
  lv_obj_t *b = lv_button_create(s->pane);
  lv_obj_set_pos(b, 8, s->next_y);
  lv_obj_set_size(b, 674, 52);
  ui_theme_control(b, 12);
  lv_obj_t *t = ui_text(b, text, UI_TYPE_BODY, UI_TEXT, 0, 0, 640, 0);
  lv_obj_center(t);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_user_data(b, (void *)(uintptr_t)action);
  lv_obj_add_event_cb(b, action_event, LV_EVENT_SHORT_CLICKED, s);
  s->next_y += 64;
}
void settings_shell_create(settings_shell_t *s, const settings_category_t *r,
                           settings_id_t cat, void (*close)(void),
                           void (*action)(unsigned)) {
  s->root = lv_screen_active();
  s->registry = r;
  s->close = close;
  s->action = action;
  ed_page(s->root);
  lv_obj_add_event_cb(s->root, deleted, LV_EVENT_DELETE, s);
  lv_obj_t *w = ed_header(s->root, "Settings", menu_event, NULL);
  lv_obj_set_x(lv_obj_get_parent(w), 910);
  /* The header callback's user data belongs to this shell, just like Save. */
  s->menu = lv_obj_get_child(s->root, 0);
  lv_obj_remove_event_cb(s->menu, menu_event);
  lv_obj_add_event_cb(s->menu, menu_event, LV_EVENT_SHORT_CLICKED, s);
  ed_icon_button(s->root, UI_ICON_CLOSE, 962, 5, close_event, s);
  editorial_rule(s->root, 260, 65, 1, 490);
  s->rail = ed_box(s->root, 22, 65, 230, 489);
  lv_obj_add_flag(s->rail, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(s->rail, LV_DIR_VER);
  s->pane = ed_box(s->root, 282, 73, 720, 430);
  lv_obj_add_flag(s->pane, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(s->pane, LV_DIR_VER);
  for (unsigned i = 0; i < SET_COUNT; i++) {
    lv_obj_t *b =
        ed_button(s->rail, r[i].title, 0, i * 37, 230, 37, select_event, s);
    s->items[i] = b;
    lv_obj_t *t = lv_obj_get_child(b, 0);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_set_width(t, 212);
    lv_obj_set_style_text_font(t, &wx_body, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_CONTROL_SURFACE),
                              LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_border_side(b, LV_BORDER_SIDE_LEFT, LV_STATE_CHECKED);
    lv_obj_set_style_border_width(b, 3, LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, lv_color_hex(UI_MINT), LV_STATE_CHECKED);
  }
  s->status = ed_text(s->root, "", UI_TYPE_BODY, UI_MUTED, 290, 512, 490, 45);
  lv_label_set_long_mode(s->status, LV_LABEL_LONG_WRAP);
  s->save =
      ed_button(s->root, "Save changes", 798, 510, 204, 50, save_event, s);
  lv_obj_set_style_bg_color(s->save, lv_color_hex(UI_MINT), 0);
  lv_obj_set_style_bg_opa(s->save, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(s->save, 0),
                              lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_set_style_opa(s->save, LV_OPA_40, LV_STATE_DISABLED);
  s->keyboard = lv_keyboard_create(s->root);
  lv_obj_set_align(s->keyboard, LV_ALIGN_TOP_LEFT);
  lv_obj_set_pos(s->keyboard, 264, 350);
  lv_obj_set_size(s->keyboard, 738, 246);
  lv_obj_set_style_text_font(s->keyboard, ui_type_font(UI_TYPE_BODY),
                             LV_PART_ITEMS);
  lv_obj_add_event_cb(s->keyboard, keyboard_done, LV_EVENT_READY, s);
  lv_obj_add_event_cb(s->keyboard, keyboard_done, LV_EVENT_CANCEL, s);
  lv_obj_add_flag(s->keyboard, LV_OBJ_FLAG_HIDDEN);
  settings_shell_select(s, cat);
}
