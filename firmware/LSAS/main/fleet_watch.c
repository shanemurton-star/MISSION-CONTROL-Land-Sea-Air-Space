#include "fleet_watch.h"
#include "aircraft_geography.h"
#include "editorial_widgets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
static void action(lv_event_t *e) {
    fleet_watch_t *v = lv_event_get_user_data(e);
    if (v->action)
        v->action((unsigned)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e)));
}
static lv_obj_t *button(fleet_watch_t *v, lv_obj_t *p, const char *name, int x, int y, int w, int h,
                        unsigned id) {
    lv_obj_t *b = ed_button(p, name, x, y, w, h, NULL, NULL);
    lv_obj_set_user_data(b, (void *)(uintptr_t)id);
    if (h < 44)
        lv_obj_set_ext_click_area(b, (44 - h + 1) / 2);
    if (name && *name)
        ed_button_emphasis(b);
    if (id < 16)
        v->controls[id] = b;
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_CONTROL_SURFACE), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_MINT), LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(b, LV_OPA_10, LV_STATE_CHECKED);
    lv_obj_set_style_border_width(b, 3, LV_STATE_CHECKED);
    lv_obj_set_style_border_side(b, LV_BORDER_SIDE_LEFT, LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, lv_color_hex(UI_MINT), LV_STATE_CHECKED);
    lv_obj_add_event_cb(b, action, LV_EVENT_SHORT_CLICKED, v);
    return b;
}
static void done(lv_event_t *e) {
    fleet_watch_t *v = lv_event_get_user_data(e);
    lv_obj_add_flag(v->keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(v->save, 304, 508);
    lv_obj_set_height(v->save, 44);
    lv_obj_remove_flag(v->observed, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(v->attributes, LV_OBJ_FLAG_HIDDEN);
}
static void focus(lv_event_t *e) {
    fleet_watch_t *v = lv_event_get_user_data(e);
    lv_keyboard_set_textarea(v->keyboard, lv_event_get_target_obj(e));
    lv_obj_remove_flag(v->keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(v->keyboard);
    lv_obj_set_pos(v->save, 304, 285);
    lv_obj_set_height(v->save, 44);
    lv_obj_move_foreground(v->save);
    lv_obj_add_flag(v->observed, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v->attributes, LV_OBJ_FLAG_HIDDEN);
}
static void deleted(lv_event_t *e) {
    fleet_watch_t *v = lv_event_get_user_data(e);
    if (lv_event_get_target_obj(e) == v->root)
        memset(v, 0, sizeof(*v));
}
void fleet_watch_create(fleet_watch_t *v, const aircraft_favorite_t *f, size_t n,
                        lv_event_cb_t menu, lv_event_cb_t close, void (*cb)(unsigned)) {
    memset(v, 0, sizeof(*v));
    v->root = lv_screen_active();
    v->action = cb;
    ed_page(v->root);
    lv_obj_add_event_cb(v->root, deleted, LV_EVENT_DELETE, v);
    lv_obj_t *wifi = ed_header(v->root, "Fleet Watch", menu, NULL);
    lv_obj_set_x(lv_obj_get_parent(wifi), 910);
    ed_icon_button(v->root, UI_ICON_CLOSE, 962, 5, close, NULL);
    v->query = lv_textarea_create(v->root);
    v->friendly = lv_textarea_create(v->root);
    lv_obj_t *fields[] = {v->query, v->friendly};
    for (unsigned i = 0; i < 2; i++) {
        lv_obj_set_pos(fields[i], i ? 420 : 22, 56);
        lv_obj_set_size(fields[i], 380, 48);
        ui_theme_control(fields[i], 4);
        lv_textarea_set_one_line(fields[i], true);
        lv_obj_set_height(fields[i], 40);
        lv_textarea_set_max_length(fields[i], i ? 27 : 19);
        lv_textarea_set_placeholder_text(fields[i], i ? "Friendly name (optional)"
                                                      : "Tail number or ICAO hex");
        lv_obj_set_style_text_font(fields[i], ui_type_font(UI_TYPE_BODY), 0);
        lv_obj_add_event_cb(fields[i], focus, LV_EVENT_SHORT_CLICKED, v);
    }
    button(v, v->root, "SEARCH", 846, 56, 156, 40, FLEET_SEARCH);
    lv_obj_set_width(v->query, 430);
    lv_obj_set_x(v->friendly, 466);
    lv_obj_set_width(v->friendly, 362);
    editorial_rule(v->root, 22, 106, 980, 1);
    editorial_rule(v->root, 282, 114, 1, 436);
    ed_text(v->root, "Saved aircraft", UI_TYPE_SECTION, UI_TEXT, 22, 114, 244, 32);
    char count[32];
    snprintf(count, sizeof(count), "%u aircraft", (unsigned)n);
    ed_text(v->root, count, UI_TYPE_BODY, UI_MUTED, 22, 146, 244, 27);
    v->saved_list = box(v->root, 22, 176, 244, 374);
    ed_scrollable(v->saved_list);
    if (!n) {
        lv_obj_t *t =
            ed_text(v->saved_list, "No saved aircraft. Search and Save Favorite to begin.",
                    UI_TYPE_BODY, UI_MUTED, 0, 8, 230, 100);
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    }
    for (unsigned i = 0; i < n && i < 8; i++) {
        lv_obj_t *b = button(v, v->saved_list, "", 0, i * 74, 241, 73, FLEET_SELECT_BASE + i);
        v->favorites[i] = b;
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_STATE_CHECKED);
        lv_obj_set_style_border_width(b, 0, LV_STATE_CHECKED);
        v->checks[i] = ed_text(b, LV_SYMBOL_OK, UI_TYPE_BODY, UI_MINT, 9, 14, 24, 30);
        lv_obj_set_style_text_font(v->checks[i], &lv_font_montserrat_20, 0);
        lv_obj_add_flag(v->checks[i], LV_OBJ_FLAG_HIDDEN);
        ed_text(b,
                f[i].friendly_name[0]  ? f[i].friendly_name
                : f[i].registration[0] ? f[i].registration
                                       : f[i].hex,
                UI_TYPE_SECTION, UI_TEXT, 42, 5, 192, 31);
        ed_text(b, f[i].registration[0] ? f[i].registration : f[i].hex, UI_TYPE_BODY, UI_MUTED, 42,
                39, 192, 25);
        editorial_rule(b, 0, 72, 241, 1);
    }
    lv_obj_t *right = box(v->root, 304, 104, 698, 390);
    v->identity = ed_text(right, "Select an aircraft", UI_TYPE_METRIC, UI_TEXT, 0, 0, 336, 48);
    v->registration = ed_text(right, "", UI_TYPE_SECTION, UI_MUTED, 0, 46, 698, 29);
    v->state = ed_text(right, "No current position", UI_TYPE_BODY, UI_AMBER, 0, 72, 698, 26);
    v->position = ed_text(right, "--", UI_TYPE_HERO, UI_TEXT, 0, 78, 698, 53);
    v->observed =
        ed_text(right, "History has not been requested", UI_TYPE_BODY, UI_MUTED, 0, 130, 698, 25);
    v->attributes = ed_text(right, "", UI_TYPE_BODY, UI_MUTED, 0, 148, 698, 25);
    button(v, right, "LOCATE NOW", 348, 0, 136, 42, FLEET_LOCATE);
    button(v, right, "EDIT", 494, 0, 80, 42, FLEET_EDIT);
    button(v, right, "REMOVE", 591, 0, 107, 42, FLEET_REMOVE);
    editorial_rule(right, 0, 172, 698, 1);
    v->history_title = ed_text(right, "Saved observations", UI_TYPE_BODY, UI_TEXT, 0, 180, 465, 26);
    v->recent_mode = button(v, right, "RECENT", 497, 178, 95, 36, FLEET_HISTORY_RECENT);
    v->year_mode = button(v, right, "YEAR", 600, 178, 98, 36, FLEET_HISTORY_MODE);
    v->history_mode = lv_obj_get_child(v->year_mode, 0);
    const char *heads[] = {"UTC", "LATITUDE / LONGITUDE", "LOCATION", "ALTITUDE", "SPEED"};
    const int xs[] = {0, 131, 335, 506, 615}, ws[] = {126, 200, 166, 104, 83};
    for (unsigned i = 0; i < 5; i++)
        ed_text(right, heads[i], UI_TYPE_SMALL, UI_MUTED, xs[i], 212, ws[i], 22);
    v->history = box(right, 0, 230, 698, 130);
    ed_scrollable(v->history);
    for (unsigned i = 0; i < AH_PAGE_SIZE; i++) {
        lv_obj_t *row = box(v->history, 0, i * 25, 698, 24);
        v->rows[i] = ed_text(row, "", UI_TYPE_SMALL, UI_TEXT, 0, 4, 126, 25);
        v->row_positions[i] = ed_text(row, "", UI_TYPE_BODY, UI_TEXT, 131, 3, 200, 25);
        v->row_locations[i] = ed_text(row, "", UI_TYPE_SMALL, UI_MUTED, 335, 4, 166, 25);
        v->row_altitudes[i] = ed_text(row, "", UI_TYPE_BODY, UI_TEXT, 506, 3, 104, 25);
        v->row_speeds[i] = ed_text(row, "", UI_TYPE_BODY, UI_TEXT, 615, 3, 83, 25);
        editorial_rule(row, 0, 24, 698, 1);
    }
    v->archive =
        ed_text(v->root, "History not yet available", UI_TYPE_SMALL, UI_MUTED, 304, 475, 460, 22);
    button(v, v->root, "NEWER", 788, 466, 100, 36, FLEET_NEWER);
    button(v, v->root, "OLDER", 902, 466, 100, 36, FLEET_OLDER);
    v->save = button(v, v->root, "SAVE FAVORITE", 304, 508, 214, 44, FLEET_SAVE);
    button(v, v->root, "PROFILE & STATUS", 532, 508, 229, 44, FLEET_PROFILE);
    button(v, v->root, "RECENT TRACK", 776, 508, 226, 44, FLEET_TRACK);
    v->storage = ed_text(v->root, "SD status pending", UI_TYPE_SMALL, UI_MUTED, 676, 19, 205, 22);
    lv_obj_set_style_text_align(v->storage, LV_TEXT_ALIGN_RIGHT, 0);
    editorial_rule(v->root, 22, 559, 980, 1);
    ed_text(v->root,
            "Saved-aircraft checks extend beyond the local radius · Provider coverage applies",
            UI_TYPE_SMALL, UI_MUTED, 22, 564, 980, 18);
    v->background = ed_text(v->root, "Background watch / Waiting for schedule", UI_TYPE_SMALL,
                            UI_MUTED, 22, 583, 980, 17);
    for (unsigned id = FLEET_LOCATE; id <= FLEET_TRACK; id++)
        if (v->controls[id])
            lv_obj_add_state(v->controls[id], LV_STATE_DISABLED);
    lv_obj_add_state(v->controls[FLEET_NEWER], LV_STATE_DISABLED);
    lv_obj_add_state(v->controls[FLEET_OLDER], LV_STATE_DISABLED);
    v->keyboard = lv_keyboard_create(v->root);
    lv_obj_set_align(v->keyboard, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(v->keyboard, 22, 340);
    lv_obj_set_size(v->keyboard, 980, 258);
    lv_obj_set_style_text_font(v->keyboard, ui_type_font(UI_TYPE_BODY), LV_PART_ITEMS);
    lv_obj_add_event_cb(v->keyboard, done, LV_EVENT_READY, v);
    lv_obj_add_event_cb(v->keyboard, done, LV_EVENT_CANCEL, v);
    lv_obj_add_flag(v->keyboard, LV_OBJ_FLAG_HIDDEN);
}
void fleet_watch_select(fleet_watch_t *v, unsigned selected, const aircraft_target_t *t,
                        const char *name) {
    if (!v->root)
        return;
    for (unsigned i = 0; i < 8; i++)
        if (v->favorites[i]) {
            if (v->checks[i])
                lv_obj_set_flag(v->checks[i], LV_OBJ_FLAG_HIDDEN, i != selected);
            if (i == selected)
                lv_obj_add_state(v->favorites[i], LV_STATE_CHECKED);
            else
                lv_obj_remove_state(v->favorites[i], LV_STATE_CHECKED);
        }
    lv_label_set_text(v->identity, name && *name        ? name
                                   : t->registration[0] ? t->registration
                                   : t->callsign[0]     ? t->callsign
                                                        : t->hex);
    ui_text_fit(v->identity, UI_TYPE_HERO);
    for (unsigned id = FLEET_LOCATE; id <= FLEET_TRACK; id++)
        if (v->controls[id])
            lv_obj_set_state(v->controls[id], LV_STATE_DISABLED,
                             !t->hex[0] || (id == FLEET_REMOVE && selected >= 8));
    char s[80];
    snprintf(s, sizeof(s), "%s / %s", t->registration[0] ? t->registration : t->hex, t->type);
    lv_label_set_text(v->registration, s);
    lv_label_set_text(v->state, "Not currently observed · Historical position");
    lv_label_set_text(v->position, "--");
    lv_label_set_text(v->observed, "Checking local SD history…");
    lv_label_set_text(v->archive, "Loading selected aircraft history…");
    lv_obj_add_state(v->controls[FLEET_NEWER], LV_STATE_DISABLED);
    lv_obj_add_state(v->controls[FLEET_OLDER], LV_STATE_DISABLED);
    lv_label_set_text(v->attributes, "");
    for (unsigned i = 0; i < AH_PAGE_SIZE; i++) {
        lv_label_set_text(v->rows[i], "");
        lv_label_set_text(v->row_positions[i], "");
        lv_label_set_text(v->row_locations[i], "");
        lv_label_set_text(v->row_altitudes[i], "");
        lv_label_set_text(v->row_speeds[i], "");
    }
}
static void utc(int64_t at, char *s, size_t n) {
    if (at <= 1577836800) {
        snprintf(s, n, "Observation time unknown");
        return;
    }
    time_t t = at;
    struct tm u;
    gmtime_r(&t, &u);
    strftime(s, n, "%b %d %Y %H:%M:%S UTC", &u);
}
void fleet_watch_position(fleet_watch_t *v, const aircraft_target_t *t, int64_t receipt,
                          bool current) {
    if (!v->root || !t->position_valid)
        return;
    char s[160], when[64];
    snprintf(s, sizeof(s), "%.4f, %.4f", t->latitude, t->longitude);
    lv_label_set_text(v->position, s);
    ui_text_fit(v->position, UI_TYPE_HERO);
    utc(t->position_age_valid ? receipt - (int64_t)ceil(t->seen_seconds) : 0, when, sizeof(when));
    if (t->position_age_valid)
        snprintf(s, sizeof(s), "%s / %s", current ? "Observed (estimated)" : "Historical", when);
    else {
        utc(receipt, when, sizeof(when));
        snprintf(s, sizeof(s), "Observed -- / received %s", when);
    }
    lv_label_set_text(v->observed, s);
    lv_label_set_text(v->state, current ? "Position currently observed"
                                        : "Not currently observed · Historical position");
    char altitude[32] = "ALT --", speed[32] = "SPEED --";
    if (t->on_ground)
        snprintf(altitude, sizeof(altitude), "GROUND");
    else if (t->altitude_valid)
        snprintf(altitude, sizeof(altitude), "%.0f FT", t->altitude_feet);
    if (t->speed_valid)
        snprintf(speed, sizeof(speed), "%.0f KT", t->ground_speed_knots);
    snprintf(s, sizeof(s), "%s / %s", altitude, speed);
    lv_label_set_text(v->attributes, s);
}
void fleet_watch_history(fleet_watch_t *v, const aircraft_history_result_t *r,
                         const aircraft_history_status_t *status) {
    if (!v->root)
        return;
    char s[256];
    lv_label_set_text(v->storage, !status->enabled          ? "SD saving disabled"
                                  : status->error != ESP_OK ? "SD archive issue"
                                  : status->paused          ? "SD saving paused"
                                                            : "SD saving enabled");
    if (v->controls[FLEET_NEWER])
        lv_obj_set_state(v->controls[FLEET_NEWER], LV_STATE_DISABLED, r->page == 0);
    if (v->controls[FLEET_OLDER])
        lv_obj_set_state(v->controls[FLEET_OLDER], LV_STATE_DISABLED,
                         r->count < AH_PAGE_SIZE || ((r->page + 1) * AH_PAGE_SIZE >= r->total));
    if (r->loading) {
        lv_label_set_text(v->archive, "Reading SD history…");
        return;
    }
    if (r->last.flags & AH_POSITION) {
        aircraft_target_t t = {.position_valid = true,
                               .latitude = r->last.latitude,
                               .longitude = r->last.longitude,
                               .altitude_valid = (r->last.flags & AH_ALTITUDE) != 0,
                               .speed_valid = (r->last.flags & AH_SPEED) != 0,
                               .on_ground = (r->last.flags & AH_GROUND) != 0,
                               .altitude_feet = r->last.altitude,
                               .ground_speed_knots = r->last.speed,
                               .position_age_valid = (r->last.flags & AH_AGE) != 0,
                               .seen_seconds = r->last.position_age};
        fleet_watch_position(v, &t, r->last.received_utc, false);
    }
    if (!(r->last.flags & AH_POSITION)) {
        lv_label_set_text(v->observed, r->error == AH_IO || r->error == AH_CORRUPT
                                           ? "SD history unavailable / last position not loaded"
                                           : "No saved position available");
        lv_label_set_text(v->state, "No current or retained position");
    }
    if (r->error == AH_IO || r->error == AH_CORRUPT)
        lv_label_set_text(v->storage, "SD history unavailable");
    for (unsigned i = 0; i < AH_PAGE_SIZE; i++) {
        if (i >= r->count) {
            lv_label_set_text(v->rows[i], "");
            lv_label_set_text(v->row_positions[i], "");
            lv_label_set_text(v->row_locations[i], "");
            lv_label_set_text(v->row_altitudes[i], "");
            lv_label_set_text(v->row_speeds[i], "");
            continue;
        }
        const ah_record_t *a = &r->rows[i];
        char date[64], alt[24] = "--", speed[24] = "--";
        utc(a->observed_utc, date, sizeof(date));
        if (a->flags & AH_ALTITUDE)
            snprintf(alt, sizeof(alt), "%.0f FT", a->altitude);
        if (a->flags & AH_SPEED)
            snprintf(speed, sizeof(speed), "%.0f KT", a->speed);
        if (a->observed_utc > 1577836800) {
            time_t at = a->observed_utc;
            struct tm tm;
            gmtime_r(&at, &tm);
            strftime(date, sizeof(date), "%b %d %H:%M UTC", &tm);
        } else
            snprintf(date, sizeof(date), "Time unknown");
        lv_label_set_text(v->rows[i], date);
        snprintf(s, sizeof(s), "%.4f, %.4f", a->latitude, a->longitude);
        lv_label_set_text(v->row_positions[i], s);
        char location[80];
        bool mapped =
            (a->flags & AH_POSITION) &&
            aircraft_geography_label(a->latitude, a->longitude, location, sizeof(location));
        lv_label_set_text(v->row_locations[i], mapped ? location : "Unmapped");
        lv_label_set_text(v->row_altitudes[i], alt);
        lv_label_set_text(v->row_speeds[i], speed);
    }
    if (r->error == AH_IO)
        snprintf(s, sizeof(s), "SD unavailable/read error / live UI still works");
    else if (r->error == AH_CORRUPT)
        snprintf(s, sizeof(s), "History CRC/read error / other records retained");
    else if (r->total)
        snprintf(s, sizeof(s), "%lu records / page %lu / %s", (unsigned long)r->total,
                 (unsigned long)r->page + 1,
                 !status->enabled ? "saving disabled"
                 : status->paused ? "saving paused"
                                  : "SD archive");
    else
        snprintf(s, sizeof(s), "No saved positions yet / %s",
                 !status->enabled ? "saving disabled"
                 : status->paused ? "saving paused"
                                  : "awaiting observations");
    lv_label_set_text(v->archive, s);
}

void fleet_watch_history_mode(fleet_watch_t *v, bool year) {
    if (!v->root)
        return;
    lv_label_set_text(v->history_title,
                      year ? "Saved observations / 365 UTC DAYS" : "Saved observations / Recent");
    lv_obj_set_state(v->year_mode, LV_STATE_CHECKED, year);
    lv_obj_set_state(v->recent_mode, LV_STATE_CHECKED, !year);
}
