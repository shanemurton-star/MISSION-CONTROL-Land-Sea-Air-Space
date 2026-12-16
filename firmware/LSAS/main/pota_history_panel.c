#include "pota_history_panel.h"
#include "editorial_widgets.h"
#include "great_lakes_projection.h"
#include "maritime_viewport.h"
#include "park_us_map.h"
#include "pota_dx_service.h"
#include "pota_history_service.h"
#include "sharp_map.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "world_map_asset.h"
extern const lv_image_dsc_t great_lakes_basemap;
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define ui_alloc(n, s) heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define ui_alloc(n, s) calloc(n, s)
#endif
typedef struct {
    lv_obj_t *root, *search, *regions, *sort, *source, *content, *detail, *footer, *timing,
        *metrics[3], *captions[3], *page, *keyboard, *map_button, *notice, *filter_band,
        *filter_mode, *filter_popup, *clock, *import_button, *provenance, *source_picker,
        *list_scroll;
    int park_scroll, detail_scroll;
    bool rendered_contacts, reset_list, reset_detail;
    lv_timer_t *timer;
    ph_query_t query;
    ph_view_t view, scratch;
    uint32_t applied, last_link, last_metadata;
    bool contacts, updating, fixture;
    uint32_t search_at, metadata_poll;
    lv_event_cb_t settings;
} panel_t;
static panel_t *ui;
static ph_query_t remembered;
static bool remembered_valid;
static int remembered_park_scroll, remembered_detail_scroll;
static lv_obj_t *label(lv_obj_t *p, const char *s, int x, int y, int w, int h, ui_type_role_t role,
                       uint32_t color) {
    lv_obj_t *o = ed_text(p, s, role, color, x, y, w, h);
    lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
    return o;
}
static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, uint32_t color) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    ui_theme_surface(o, color, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
static lv_obj_t *button(lv_obj_t *p, const char *s, int x, int y, int w, lv_event_cb_t action,
                        void *data) {
    lv_obj_t *b = ed_button(p, s, x, y, w, 44, action, data);
    lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
    if (strcmp(s, "?")) {
        ed_button_emphasis(b);
        lv_obj_set_style_bg_color(b, lv_color_hex(UI_CONTROL_SURFACE), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 8, 0);
    }
    return b;
}
static void render(void);
static void request(bool importing) {
    ui->view.busy = true;
    lv_label_set_text(
        ui->notice, importing && ui->query.source == PH_POTA_ACCOUNT ? "Refreshing park summary..."
                    : importing ? "Importing from SD; previous generation retained until verified"
                                : "Loading history...");
    if (ui->query.metric < 2)
        lv_label_set_text(ui->footer, "Loading POTA award records...");
    if (!ui->fixture)
        pota_history_request(&ui->query, importing);
}
static void destroyed(lv_event_t *e) {
    panel_t *p = lv_event_get_user_data(e);
    if (lv_event_get_target_obj(e) != p->root)
        return;
    if (p->timer)
        lv_timer_delete(p->timer);
    remembered_park_scroll = p->list_scroll && lv_obj_is_valid(p->list_scroll)
                                 ? lv_obj_get_scroll_y(p->list_scroll)
                                 : p->park_scroll;
    remembered_detail_scroll =
        p->detail && lv_obj_is_valid(p->detail) ? lv_obj_get_scroll_y(p->detail) : p->detail_scroll;
    remembered = p->query;
    remembered_valid = true;
    if (ui == p)
        ui = NULL;
    free(p);
}
static void close_page(lv_event_t *e) {
    (void)e;
    if (ui)
        lv_obj_delete(ui->root);
}
static void close_layer(lv_event_t *e) { lv_obj_delete(lv_event_get_user_data(e)); }
static void help(lv_event_t *e) {
    (void)e;
    lv_obj_t *o = box(ui->root, 88, 150, 848, 300, UI_INNER_SURFACE);
    label(o, ph_metric_title(ui->query.metric), 24, 22, 740, 34, UI_TYPE_SECTION, UI_TEXT);
    label(o, ph_metric_help(ui->query.metric), 24, 75, 790, 134, UI_TYPE_BODY, UI_MUTED);
    button(o, "Close", 662, 234, 156, close_layer, o);
}
static void source_changed(lv_event_t *e) {
    (void)e;
    if (!ui || ui->updating)
        return;
    ui->query.source = (ph_source_t[]){
        PH_QRZ, PH_LOCAL_ADIF, PH_PARK_SUMMARY}[lv_dropdown_get_selected(ui->source_picker)];
    ui->query.page = ui->query.contact_page = 0;
    ui->reset_list = ui->reset_detail = true;
    ui->query.selected[0] = 0;
    ui->query.selected_award = 0;
    ui->contacts = false;
    ui->query.map = false;
    memset(&ui->view, 0, sizeof(ui->view));
    ui->view.source = ui->query.source;
    render();
    request(false);
}
static void import_history(lv_event_t *e) {
    (void)e;
    request(true);
}
static void sort_change(lv_event_t *e) {
    (void)e;
    if (ui->updating)
        return;
    ui->query.sort =
        lv_dropdown_get_selected(ui->sort) + (ui->query.source == PH_POTA_ACCOUNT ? PH_NAME : 0);
    ui->query.page = 0;
    request(false);
}
static void region_change(lv_event_t *e) {
    (void)e;
    if (ui->updating)
        return;
    unsigned n = lv_dropdown_get_selected(ui->regions);
    ui->query.region[0] = 0;
    if (n)
        lv_dropdown_get_selected_str(ui->regions, ui->query.region, sizeof(ui->query.region));
    ui->query.page = 0;
    ui->query.selected[0] = 0;
    request(false);
}
static void keyboard_done(lv_event_t *e) {
    (void)e;
    if (ui->keyboard) {
        lv_obj_delete(ui->keyboard);
        ui->keyboard = NULL;
    }
    ui->search_at = 0;
    snprintf(ui->query.search, sizeof(ui->query.search), "%s", lv_textarea_get_text(ui->search));
    ui->query.page = 0;
    request(false);
}
static void search_event(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (!ui || ui->updating)
        return;
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        if (!ui->keyboard) {
            ui->keyboard = lv_keyboard_create(ui->root);
            lv_obj_set_size(ui->keyboard, 1024, 244);
            lv_obj_align(ui->keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
            lv_keyboard_set_textarea(ui->keyboard, ui->search);
            lv_obj_add_event_cb(ui->keyboard, keyboard_done, LV_EVENT_READY, NULL);
            lv_obj_add_event_cb(ui->keyboard, keyboard_done, LV_EVENT_CANCEL, NULL);
        }
    } else if (code == LV_EVENT_VALUE_CHANGED)
        ui->search_at = lv_tick_get();
}
static void select_row(lv_event_t *e) {
    unsigned i = (uintptr_t)lv_event_get_user_data(e);
    if (i >= ui->view.row_count)
        return;
    snprintf(ui->query.selected, PH_REF, "%s", ui->view.rows[i].reference);
    ui->query.selected_role = ui->view.rows[i].role;
    ui->query.selected_date = ui->view.rows[i].last;
    ui->query.contact_page = 0;
    ui->reset_detail = true;
    ui->contacts = false;
    ui->view.selected = ui->view.rows[i];
    ui->view.selected_modes_known = false;
    ui->view.contact_count = ui->view.contact_total = 0;
    memset(ui->view.contacts_page, 0, sizeof(ui->view.contacts_page));
    ui->view.busy = true;
    ui->view.has_selected = true;
    render();
    request(false);
}
static void page(lv_event_t *e) {
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    unsigned *p = ui->contacts ? &ui->query.contact_page : &ui->query.page;
    unsigned count = ui->contacts ? ui->view.contact_total : ui->view.matched;
    if (d > 0 && (*p + 1) * 6 < count)
        (*p)++;
    else if (d < 0 && *p)
        (*p)--;
    else
        return;
    ui->reset_list = true;
    request(false);
}
static void toggle_map(lv_event_t *e) {
    (void)e;
    ui->query.map = !ui->query.map;
    ui->contacts = false;
    render();
}
static void contacts(lv_event_t *e) {
    (void)e;
    if (ui->query.source == PH_POTA_ACCOUNT)
        return;
    ui->contacts = !ui->contacts;
    ui->query.map = false;
    render();
}
static void apply_filters(lv_event_t *e) {
    (void)e;
    ui->query.band[0] = ui->query.mode[0] = 0;
    if (lv_dropdown_get_selected(ui->filter_band))
        lv_dropdown_get_selected_str(ui->filter_band, ui->query.band, sizeof(ui->query.band));
    if (lv_dropdown_get_selected(ui->filter_mode))
        lv_dropdown_get_selected_str(ui->filter_mode, ui->query.mode, sizeof(ui->query.mode));
    ui->query.contact_page = 0;
    lv_obj_delete(ui->filter_popup);
    ui->filter_popup = NULL;
    request(false);
}
static void filters(lv_event_t *e) {
    (void)e;
    lv_obj_t *p = box(ui->root, 214, 164, 596, 262, UI_INNER_SURFACE);
    ui->filter_popup = p;
    label(p, "CONTACT FILTERS", 24, 22, 530, 32, UI_TYPE_SECTION, UI_TEXT);
    label(p, "Band", 24, 80, 240, 28, UI_TYPE_BODY, UI_MUTED);
    label(p, "Mode", 310, 80, 240, 28, UI_TYPE_BODY, UI_MUTED);
    ui->filter_band = lv_dropdown_create(p);
    lv_obj_set_pos(ui->filter_band, 24, 112);
    lv_obj_set_size(ui->filter_band, 246, 44);
    lv_dropdown_set_options(
        ui->filter_band, "All "
                         "bands\n160M\n80M\n60M\n40M\n30M\n20M\n17M\n15M\n12M\n10M\n6M\n2M\n70CM");
    ui_theme_control(ui->filter_band, 6);
    ui->filter_mode = lv_dropdown_create(p);
    lv_obj_set_pos(ui->filter_mode, 310, 112);
    lv_obj_set_size(ui->filter_mode, 262, 44);
    lv_dropdown_set_options(ui->filter_mode,
                            "All modes\nCW\nSSB\nFT8\nFT4\nFM\nAM\nRTTY\nPSK31\nJS8\nQ65");
    ui_theme_control(ui->filter_mode, 6);
    if (ui->query.band[0]) {
        int index = lv_dropdown_get_option_index(ui->filter_band, ui->query.band);
        if (index >= 0)
            lv_dropdown_set_selected(ui->filter_band, index);
    }
    if (ui->query.mode[0]) {
        int index = lv_dropdown_get_option_index(ui->filter_mode, ui->query.mode);
        if (index >= 0)
            lv_dropdown_set_selected(ui->filter_mode, index);
    }
    button(p, "Cancel", 24, 190, 246, close_layer, p);
    button(p, "Apply", 310, 190, 262, apply_filters, NULL);
}
static void contact_detail(lv_event_t *e) {
    unsigned n = (uintptr_t)lv_event_get_user_data(e);
    if (n >= ui->view.contact_count)
        return;
    const ph_contact_t *q = &ui->view.contacts_page[n];
    lv_obj_t *o = box(ui->root, 160, 130, 704, 340, UI_INNER_SURFACE);
    char text[640];
    label(o, q->call, 28, 24, 580, 44, UI_TYPE_PAGE, UI_MINT);
    snprintf(text, sizeof(text),
             "%04u-%02u-%02u  %02u:%02u:%02u UTC%s\n%s  /  %s %s    Sent %s / "
             "Received %s\nStation %s   /   Park %s\nLocal ADIF record; official "
             "POTA credit unknown\nRecord ID %016llX",
             q->date / 10000, q->date / 100 % 100, q->date % 100, q->time / 10000,
             q->time / 100 % 100, q->time % 100, q->minute_precision ? " (minute precision)" : "",
             q->band, q->mode, q->submode, q->sent[0] ? q->sent : "--",
             q->received[0] ? q->received : "--", q->station, ui->view.selected.reference,
             (unsigned long long)q->id);
    label(o, text, 28, 86, 650, 180, UI_TYPE_BODY, UI_TEXT);
    button(o, "Close", 504, 282, 168, close_layer, o);
}
static void date(char *out, size_t n, unsigned value) {
    if (value)
        snprintf(out, n, "%04u-%02u-%02u", value / 10000, value / 100 % 100, value % 100);
    else
        snprintf(out, n, "Not supplied");
}
static bool regional_geometry(int w, int h, maritime_viewport_t *v) {
    const ph_park_t *p = &ui->view.selected;
    if (p->latitude < GREAT_LAKES_SOUTH || p->latitude > GREAT_LAKES_NORTH ||
        p->longitude < GREAT_LAKES_WEST || p->longitude > GREAT_LAKES_EAST)
        return false;
    maritime_viewport_init(v, w, h);
    maritime_viewport_zoom(v, 2);
    int x, y;
    maritime_viewport_project(v, p->latitude, p->longitude, &x, &y);
    maritime_viewport_pan(v, w / 2 - x, h / 2 - y);
    if (!maritime_viewport_project(v, p->latitude, p->longitude, &x, &y)) {
        maritime_viewport_zoom(v, 1);
        if (!maritime_viewport_project(v, p->latitude, p->longitude, &x, &y))
            return false;
    }
    return true;
}
static bool selected_us(void) {
    const ph_park_t *p = &ui->view.selected;
    return !strncmp(p->reference, "US-", 3) && park_us_contains(p->latitude, p->longitude);
}
static void world_transform(int w, int h, bool all, double *ox, double *oy, double *sx,
                            double *sy) {
    *sx = (w - 1) / 575.;
    *sy = (h - 1) / 287.;
    *ox = *oy = 0;
    if (!all) {
        if (ui->view.has_selected && ui->view.selected.coordinates) {
            double scale = fmin(*sx, *sy) * 4;
            *sx = *sy = scale;
            *ox = w * .5 - (ui->view.selected.longitude + 180) / 360 * 575 * scale;
            *oy = h * .5 - (90 - ui->view.selected.latitude) / 180 * 287 * scale;
            *ox = fmin(0, fmax(w - 1 - 575 * scale, *ox));
            *oy = fmin(0, fmax(h - 1 - 287 * scale, *oy));
        }
        return;
    }
    if (!ui->view.map_count)
        return;
    double left = 575, right = 0, top = 287, bottom = 0;
    for (unsigned i = 0; i < ui->view.map_count; i++) {
        const ph_map_point_t *p = &ui->view.map_points[i];
        double x = (p->longitude + 180) / 360. * 575, y = (90 - p->latitude) / 180. * 287;
        left = fmin(left, x);
        right = fmax(right, x);
        top = fmin(top, y);
        bottom = fmax(bottom, y);
    }
    double base = fmin(*sx, *sy), scale = fmin(base * 4, fmin((w - 24) / fmax(12, right - left),
                                                              (h - 24) / fmax(12, bottom - top)));
    scale = fmax(base, scale);
    *sx = *sy = scale;
    *ox = w * .5 - (left + right) * .5 * scale;
    *oy = h * .5 - (top + bottom) * .5 * scale;
    *ox = fmin(0, fmax(w - 1 - 575 * scale, *ox));
    *oy = fmin(0, fmax(h - 1 - 287 * scale, *oy));
}
static void map_marker(lv_event_t *e) {
    const ph_park_t *p = &ui->view.selected;
    bool all = lv_event_get_user_data(e) != NULL;
    if (!all && !p->coordinates)
        return;
    lv_obj_t *o = lv_event_get_target_obj(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    int w = lv_obj_get_width(o), h = lv_obj_get_height(o), x, y;
    maritime_viewport_t viewport;
    if (all) {
        double ox, oy, sx, sy;
        world_transform(w, h, true, &ox, &oy, &sx, &sy);
        lv_draw_rect_dsc_t dot;
        lv_draw_rect_dsc_init(&dot);
        dot.bg_opa = LV_OPA_COVER;
        dot.radius = LV_RADIUS_CIRCLE;
        for (unsigned i = 0; i < ui->view.map_count; i++) {
            const ph_map_point_t *point = &ui->view.map_points[i];
            x = lround(ox + (point->longitude + 180) / 360. * 575 * sx);
            y = lround(oy + (90 - point->latitude) / 180. * 287 * sy);
            bool chosen = p->coordinates && fabs(point->latitude - p->latitude) < .0001 &&
                          fabs(point->longitude - p->longitude) < .0001;
            int radius = chosen ? 2 : 1;
            dot.bg_color = lv_color_hex(chosen ? UI_AMBER : UI_ICON);
            lv_area_t at = {a.x1 + x - radius, a.y1 + y - radius, a.x1 + x + radius,
                            a.y1 + y + radius};
            lv_draw_rect(lv_event_get_layer(e), &dot, &at);
        }
        return;
    }
    if (selected_us()) {
        park_us_project(p->latitude, p->longitude, w, h, &x, &y);
    } else if (regional_geometry(w, h, &viewport)) {
        if (!maritime_viewport_project(&viewport, p->latitude, p->longitude, &x, &y))
            return;
    } else {
        double ox, oy, sx, sy;
        world_transform(w, h, false, &ox, &oy, &sx, &sy);
        x = lround(ox + (p->longitude + 180) / 360. * 575 * sx);
        y = lround(oy + (90 - p->latitude) / 180. * 287 * sy);
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(UI_AMBER);
    d.bg_opa = LV_OPA_COVER;
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t dot = {a.x1 + x - 5, a.y1 + y - 5, a.x1 + x + 5, a.y1 + y + 5};
    lv_draw_rect(lv_event_get_layer(e), &d, &dot);
}
static void map(lv_obj_t *p, int x, int y, int w, int h, bool all) {
    lv_obj_t *b = box(p, x, y, w, h, UI_PAGE_SURFACE);
    if (!all && (!ui->view.has_selected || !ui->view.selected.coordinates)) {
        label(b, "Park coordinates not loaded", 10, h / 2 - 14, w - 20, 32, UI_TYPE_BODY, UI_MUTED);
        return;
    }
    if (!all && selected_us()) {
        park_us_map(b, w, h);
        lv_obj_add_event_cb(b, map_marker, LV_EVENT_DRAW_POST, NULL);
        return;
    }
    maritime_viewport_t viewport;
    bool regional = !all && regional_geometry(w, h, &viewport);
    int mw = regional ? w : (w < 2 * h ? w : 2 * h), mh = regional ? h : mw / 2;
    lv_obj_t *plot = box(b, (w - mw) / 2, (h - mh) / 2, mw, mh, UI_PAGE_SURFACE);
    lv_obj_set_style_radius(plot, 0, 0);
    double ox = 0, oy = 0, sx = 1, sy = 1;
    world_transform(mw, mh, all, &ox, &oy, &sx, &sy);
    lv_obj_t *img = lv_image_create(plot);
    lv_image_set_pivot(img, 0, 0);
    if (regional) {
        int ix, iy, scale;
        maritime_viewport_image(&viewport, &ix, &iy, &scale);
        lv_image_set_src(img, &great_lakes_basemap);
        lv_image_set_scale(img, scale / 2);
        lv_obj_set_pos(img, ix, iy);
    } else {
        lv_image_set_src(img, world_map_asset());
        lv_image_set_scale_x(img, lround(sx * 575 / 511 * 256));
        lv_image_set_scale_y(img, lround(sy * 287 / 255 * 256));
        lv_obj_set_pos(img, lround(ox), lround(oy));
    }
    sharp_map_view_t *sharp =
        sharp_map_attach(plot, regional ? SHARP_LAKES : SHARP_WORLD, mw, mh, LV_EVENT_DRAW_POST);
    sharp_map_fallback(sharp, img);
    if (regional) {
        int ix, iy, scale;
        maritime_viewport_image(&viewport, &ix, &iy, &scale);
        sharp_map_set(sharp, ix, iy, scale / 256., scale / 256.);
    } else
        sharp_map_set(sharp, ox, oy, sx, sy);
    sharp_map_status_label(sharp, label(b, "", 10, h - 22, w - 20, 22, UI_TYPE_SMALL, UI_MUTED));
    if (!all)
        sharp_map_status_prefix(sharp, "Selected / ");
    lv_obj_add_event_cb(plot, map_marker, LV_EVENT_DRAW_POST, all ? (void *)1 : NULL);
}
static void select_award(lv_event_t *e) {
    unsigned i = (uintptr_t)lv_event_get_user_data(e);
    if (i >= ui->view.award_rows)
        return;
    ui->reset_detail = true;
    ui->query.selected_award = ui->view.awards[i].id;
    ui->view.selected_award = ui->view.awards[i];
    ui->view.award_selected = true;
    render();
    request(false);
}
static void render_awards(void) {
    ph_view_t *v = &ui->view;
    char text[256];
    const char *captions[] = {"AWARDS EARNED", "ENDORSEMENTS", "MATCHING AWARD GROUPS"};
    unsigned counts[] = {v->award_total, v->endorsement_total, v->matched};
    for (unsigned i = 0; i < 3; i++) {
        lv_label_set_text(ui->captions[i], captions[i]);
        snprintf(text, sizeof(text), "%u", counts[i]);
        lv_label_set_text(ui->metrics[i], v->loaded ? text : "--");
    }
    lv_obj_t *hide[] = {ui->regions, ui->sort, ui->source, ui->map_button, ui->source_picker};
    for (unsigned i = 0; i < 5; i++)
        lv_obj_add_flag(hide[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(ui->search, 1000);
    lv_textarea_set_placeholder_text(ui->search, "Search award name, band, mode or endorsement...");
    label(ui->content, "AWARD / ISSUE DATE", 18, 8, 444, 24, UI_TYPE_CAPTION, UI_MUTED);
    label(ui->content, "ENDORSEMENTS", 460, 8, 162, 24, UI_TYPE_CAPTION, UI_MUTED);
    for (unsigned i = 0; i < v->award_rows; i++) {
        const ph_award_t *a = &v->awards[i];
        lv_obj_t *r = box(ui->content, 6, 44 + i * 40, 628, 39,
                          v->award_selected && a->id == v->selected_award.id ? UI_SELECTED_SURFACE
                                                                             : UI_PANEL_SURFACE);
        label(r, a->name, 12, 0, 474, 23, UI_TYPE_BODY, UI_TEXT);
        date(text, sizeof(text), a->granted);
        label(r, text, 12, 21, 440, 17, UI_TYPE_SMALL, UI_MUTED);
        snprintf(text, sizeof(text), "%u", a->endorsement_count);
        lv_obj_t *n = label(r, text, 494, 5, 120, 28, UI_TYPE_BODY, UI_MINT);
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, select_award, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
    }
    if (!v->award_rows)
        label(ui->content,
              v->busy     ? "Loading POTA award records..."
              : v->loaded ? "No matching awards"
                          : "Award records unavailable. Tap Refresh POTA to retry.",
              18, 100, 600, 100, UI_TYPE_BODY, UI_MUTED);
    snprintf(text, sizeof(text), "%u-%u of %u", v->award_rows ? v->page * PH_PAGE + 1 : 0,
             v->page * PH_PAGE + v->award_rows, v->matched);
    label(ui->page, text, 0, 9, 144, 28, UI_TYPE_BODY, UI_MUTED);
    lv_obj_t *previous = button(ui->page, "Previous", 146, 0, 112, page, (void *)(intptr_t)-1),
             *next = button(ui->page, "Next", 270, 0, 112, page, (void *)(intptr_t)1);
    if (!v->page)
        lv_obj_add_state(previous, LV_STATE_DISABLED);
    if ((v->page + 1) * PH_PAGE >= v->matched)
        lv_obj_add_state(next, LV_STATE_DISABLED);
    label(ui->detail, "ISSUED AWARD", 16, 12, 320, 32, UI_TYPE_SECTION, UI_TEXT);
    if (v->award_selected) {
        const ph_award_t *a = &v->selected_award;
        lv_obj_t *name = label(ui->detail, a->name, 16, 50, 316, 64, UI_TYPE_SECTION, UI_MINT);
        lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(name, LV_SIZE_CONTENT);
        lv_obj_update_layout(name);
        int detail_y = 58 + lv_obj_get_height(name);
        char granted[24], last[24];
        date(granted, sizeof(granted), a->granted);
        date(last, sizeof(last), a->last_endorsed);
        snprintf(text, sizeof(text), "Granted %s\nLast endorsed %s", granted, last);
        label(ui->detail, text, 16, detail_y, 306, 54, UI_TYPE_BODY, UI_TEXT);
        snprintf(text, sizeof(text), "ENDORSEMENTS / %u", a->endorsement_count);
        label(ui->detail, text, 16, detail_y + 62, 306, 28, UI_TYPE_CAPTION, UI_TEXT);
        lv_obj_t *scroll = box(ui->detail, 8, detail_y + 96, 312, LV_SIZE_CONTENT, UI_PAGE_SURFACE);
        lv_obj_t *details =
            label(scroll, a->endorsement_count ? a->endorsements : "No endorsements issued", 8, 8,
                  296, 0, UI_TYPE_BODY, UI_TEXT);
        lv_label_set_long_mode(details, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(details, LV_SIZE_CONTENT);
    } else
        label(ui->detail, "Select an award to see its issue date and endorsements.", 16, 80, 316,
              120, UI_TYPE_BODY, UI_MUTED);
    lv_obj_add_flag(ui->notice, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(ui->import_button, 808, 518);
    lv_obj_set_width(ui->import_button, 194);
    lv_obj_set_width(lv_obj_get_child(ui->import_button, 0), 194);
    lv_label_set_text(ui->timing, "POTA profile / saved on SD");
}
static void render(void) {
    if (!ui)
        return;
    ui->updating = true;
    if (ui->reset_list)
        ui->park_scroll = 0;
    else if (ui->list_scroll && lv_obj_is_valid(ui->list_scroll) && !ui->rendered_contacts)
        ui->park_scroll = lv_obj_get_scroll_y(ui->list_scroll);
    if (ui->applied || lv_obj_get_child_count(ui->detail))
        ui->detail_scroll = ui->reset_detail ? 0 : lv_obj_get_scroll_y(ui->detail);
    ui->reset_list = ui->reset_detail = false;
    ui->list_scroll = NULL;
    ph_view_t *v = &ui->view;
    char text[256];
    bool account = ui->query.source == PH_POTA_ACCOUNT;
    bool official = ui->query.source == PH_POTA_PROFILE;
    if (account)
        ui->contacts = false;
    lv_label_set_text(ui->captions[0],
                      account ? (ui->query.role == PH_ACTIVATED ? "OFFICIAL PARKS ACTIVATED"
                                                                : "OFFICIAL PARKS HUNTED")
                      : official && ui->query.metric == 4 ? "ACTIVATION RECORDS"
                      : ui->query.source == PH_LOCAL_ADIF ? "PARKS IN THIS IMPORT"
                                                          : "PARKS IN LINKED LOG");
    lv_label_set_text(ui->captions[1], account                 ? "PARKS LISTED"
                                       : ui->query.geography   ? "PARK-QSO RELATIONS"
                                       : ui->query.metric == 3 ? "PARK QSOs / PARK"
                                       : v->summary_only       ? "REPORTED PARK QSOs"
                                                               : "AVAILABLE QSOs");
    if (account)
        lv_label_set_text(ui->captions[2], "LOCATED RESULTS");
    for (unsigned i = 0; i < 3; i++) {
        if (i == 0)
            snprintf(text, sizeof(text), "%u",
                     account && v->official_total_known  ? v->official_total
                     : official && ui->query.metric == 4 ? v->activity_count
                                                         : v->parks);
        else if (i == 1) {
            if (account)
                snprintf(text, sizeof(text), "%u", v->parks);
            else if (ui->query.metric == 3 && v->contacts_known && v->parks)
                snprintf(text, sizeof(text), "%.1f", (double)v->park_contacts / v->parks);
            else if (v->contacts_known)
                snprintf(text, sizeof(text), "%u", v->contacts);
            else
                snprintf(text, sizeof(text), "--");
        } else {
            if (account)
                snprintf(text, sizeof(text), "%u", v->map_known);
            else if (v->regions_known)
                snprintf(text, sizeof(text), "%u", v->regions);
            else
                snprintf(text, sizeof(text), "--");
        }
        lv_label_set_text(ui->metrics[i],
                          (v->loaded || (account && i == 0 && v->official_total_known)) ? text
                                                                                        : "--");
    }
    if (account) {
        lv_obj_set_pos(ui->import_button, 808, 518);
        lv_obj_set_pos(ui->notice, 22, 578);
        lv_obj_set_width(ui->notice, 980);
        lv_obj_set_width(ui->footer, 1);
        lv_obj_add_flag(ui->footer, LV_OBJ_FLAG_HIDDEN);
    }
    if (account)
        lv_label_set_text(lv_obj_get_child(ui->map_button, 0),
                          ui->query.map ? "Park list" : "All parks map");
    lv_label_set_text(lv_obj_get_child(ui->import_button, 0), account    ? "Refresh Park Summary"
                                                              : official ? "Refresh POTA"
                                                              : ui->query.source == PH_QRZ
                                                                  ? "Sync QRZ"
                                                                  : "Import SD");
    lv_obj_clean(ui->content);
    lv_obj_clean(ui->detail);
    lv_obj_clean(ui->page);
    lv_label_set_text(ui->footer,
                      v->message[0] ? v->message : "Select a source and import history from SD");
    if (v->imported_at > 0) {
        time_t at = v->imported_at;
        struct tm tm;
        gmtime_r(&at, &tm);
        snprintf(text, sizeof(text), "Imported %04d-%02d-%02d / Manual import", tm.tm_year + 1900,
                 tm.tm_mon + 1, tm.tm_mday);
    } else
        snprintf(text, sizeof(text), "Manual import / No remote schedule");
    if (ui->query.source == PH_QRZ)
        snprintf(text, sizeof(text), "QRZ-linked SD history / automatic sync");
    if (official)
        snprintf(text, sizeof(text), "POTA recent records / cached on SD");
    if (account)
        text[0] = 0;
    lv_label_set_text(ui->timing, text);
    lv_label_set_text(ui->notice,
                      v->busy     ? "Loading history..."
                      : v->failed ? (v->loaded ? "Import/read issue; last good data retained"
                                               : "History unavailable; retry or import")
                      : account   ? "Official POTA park summaries"
                      : official  ? "POTA-reported activations / recent records only"
                      : v->source == PH_LOCAL_ADIF ? "Local records / partial / not official credit"
                      : v->source == PH_QRZ ? "QRZ-linked records / local history, not POTA credit"
                                            : "Park summaries / no QSO-level records");
    if (!account && !official && ui->query.metric >= 2 && ui->query.metric <= 6) {
        bool density = ui->query.metric == 3;
        lv_label_set_text(ui->captions[0],
                          density ? (v->summary_only ? "REPORTED QSOs / PARK" : "PARK QSOs / PARK")
                          : v->summary_only ? "REPORTED PARK QSOs"
                                            : "AVAILABLE QSOs");
        if (v->loaded && v->contacts_known && (!density || v->parks)) {
            if (density)
                snprintf(text, sizeof(text), "%.1f", (double)v->park_contacts / v->parks);
            else
                snprintf(text, sizeof(text), "%u", v->contacts);
        } else
            snprintf(text, sizeof(text), "--");
        lv_label_set_text(ui->metrics[0], text);
        ed_fit(ui->metrics[0]);
        lv_label_set_text(ui->captions[1], ui->query.source == PH_QRZ ? "PARKS IN LINKED LOG"
                                                                      : "PARKS IN THIS IMPORT");
        snprintf(text, sizeof(text), "%u", v->parks);
        lv_label_set_text(ui->metrics[1], v->loaded ? text : "--");
        ed_fit(ui->metrics[1]);
    }
    lv_label_set_text(ui->captions[2], "HISTORY COVERAGE");
    lv_label_set_text(ui->metrics[2], !v->loaded                   ? "PENDING"
                                      : account || v->summary_only ? "SUMMARY"
                                                                   : "PARTIAL");
    ed_fit(ui->metrics[2]);
    const char *origin = account    ? "Official POTA park summary · QSO identities not supplied"
                         : official ? "POTA public records · Recent records only"
                         : ui->query.source == PH_QRZ
                             ? "QRZ-linked logbook · Local records, not official POTA credit"
                         : v->summary_only
                             ? "Imported summary · No QSO-level records"
                             : "Imported ADIF · Local records, not official POTA credit";
    lv_label_set_text(ui->provenance, origin);
    lv_obj_set_flag(ui->source_picker, LV_OBJ_FLAG_HIDDEN, account || official);
    lv_obj_set_flag(ui->source, LV_OBJ_FLAG_HIDDEN, !(account || official));
    if (ui->query.metric < 2) {
        render_awards();
        lv_obj_scroll_to_y(ui->detail, ui->detail_scroll, LV_ANIM_OFF);
        ui->updating = false;
        return;
    }

    if (ui->contacts) {
        button(ui->content, "Filters", 490, 4, 132, filters, NULL);
        label(ui->content, "CALL / BAND / MODE", 18, 8, 360, 24, UI_TYPE_CAPTION, UI_MUTED);
        label(ui->content, "UTC DATE / TIME", 397, 8, 210, 24, UI_TYPE_CAPTION, UI_MUTED);
        for (unsigned i = 0; i < v->contact_count; i++) {
            const ph_contact_t *q = &v->contacts_page[i];
            lv_obj_t *r = box(ui->content, 10, 44 + i * 40, 618, 39, UI_PANEL_SURFACE);
            snprintf(text, sizeof(text), "%s   %s %s", q->call, q->band, q->mode);
            label(r, text, 8, 3, 368, 34, UI_TYPE_BODY, UI_TEXT);
            snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u", q->date / 10000,
                     q->date / 100 % 100, q->date % 100, q->time / 10000, q->time / 100 % 100);
            label(r, text, 388, 3, 224, 34, UI_TYPE_BODY, UI_MUTED);
            lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(r, contact_detail, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
        }
        snprintf(text, sizeof(text), "%u-%u / %u records",
                 v->contact_count ? v->contact_page * 6 + 1 : 0,
                 v->contact_page * 6 + v->contact_count, v->contact_total);
    } else if (ui->query.map) {
        label(ui->content,
              account ? (ui->query.role == PH_ACTIVATED ? "ACTIVATED PARK LOCATIONS"
                                                        : "HUNTED PARK LOCATIONS")
                      : "PARK LOCATION",
              18, 8, 600, 28, UI_TYPE_SECTION, UI_TEXT);
        map(ui->content, 18, 8, 600, 240, account);
        if (account)
            snprintf(text, sizeof(text), "%u of %u matching parks located%s / amber: selected park",
                     v->map_count, v->map_total, v->map_known > v->map_count ? " (map limit)" : "");
        else
            snprintf(text, sizeof(text), "%s",
                     v->has_selected && v->selected.coordinates
                         ? "Selected park / representative point, not contact GPS"
                         : "No coordinate inferred from a callsign, region or nearby "
                           "live spot");
        label(ui->content, text, 18, 268, 600, 20, UI_TYPE_SMALL, UI_MUTED);
        snprintf(text, sizeof(text), "%u matching parks", v->matched);
    } else {
        label(ui->content, "PARK / REFERENCE", 48, 8, 340, 24, UI_TYPE_CAPTION, UI_MUTED);
        label(ui->content, account ? "CREDITS" : "QSOs", 404, 8, 68, 24, UI_TYPE_CAPTION, UI_MUTED);
        label(ui->content, account ? "LOCATION" : "LAST OBSERVED", 485, 8, 146, 24, UI_TYPE_CAPTION,
              UI_MUTED);
        lv_obj_t *records = ed_box(ui->content, 0, 44, 628, 244);
        ed_scrollable(records);
        ui->list_scroll = records;
        for (unsigned i = 0; i < v->row_count; i++) {
            const ph_park_t *p = &v->rows[i];
            bool chosen = v->has_selected && p->role == v->selected.role &&
                          !strcmp(p->reference, v->selected.reference) &&
                          (!official || p->last == v->selected.last);
            lv_obj_t *r =
                box(records, 6, i * 48, 628, 47, chosen ? UI_SELECTED_SURFACE : UI_PANEL_SURFACE);
            editorial_rule(r, 0, 46, 628, 1);
            if (chosen) {
                lv_obj_t *check = label(r, LV_SYMBOL_OK, 9, 10, 25, 30, UI_TYPE_BODY, UI_MINT);
                lv_obj_set_style_text_font(check, &lv_font_montserrat_20, 0);
            }
            label(r, p->name[0] ? p->name : p->reference, 42, 0, 338, 28, UI_TYPE_SECTION, UI_TEXT);
            snprintf(text, sizeof(text), "%s%s%s", p->reference,
                     account                   ? ""
                     : p->region[0]            ? " / "
                     : p->role == PH_ACTIVATED ? " / Own park"
                                               : " / Hunted park",
                     account ? "" : p->region);
            label(r, text, 42, 28, 338, 16, UI_TYPE_SMALL, UI_MUTED);
            if (p->contacts_known)
                snprintf(text, sizeof(text), "%u", p->contacts);
            else
                snprintf(text, sizeof(text), "--");
            lv_obj_t *count = label(r, text, 396, 7, 66, 32, UI_TYPE_SECTION, UI_MINT);
            lv_obj_set_style_text_align(count, LV_TEXT_ALIGN_CENTER, 0);
            if (account)
                snprintf(text, sizeof(text), "%s", p->region[0] ? p->region : "Not supplied");
            else
                date(text, sizeof(text), p->last);
            label(r, text, 482, 7, 143, 26, UI_TYPE_BODY, UI_TEXT);
            lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(r, select_row, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
        }
        if (!v->row_count)
            label(ui->content,
                  v->loaded ? "No matching park rows"
                  : account ? "OFFICIAL PARK LIST UNAVAILABLE\n\nConnect POTA "
                              "Account in Settings, then tap Refresh Park Summary."
                  : ui->query.source == PH_QRZ
                      ? "WAITING FOR QRZ HISTORY\n\nPark references are recovered "
                        "automatically from your QRZ logbook and saved to SD.\n\nNo "
                        "ADIF upload is required. The first backfill can take a few "
                        "minutes."
                  : official ? "POTA ACTIVATIONS\n\nPublic recent records are loading. Tap "
                               "Refresh POTA to retry. Individual QSO identities are not "
                               "supplied by this source."
                             : "NO PARK HISTORY LOADED\n\nImport an ADIF file "
                               "containing STATION_CALLSIGN and structured POTA_REF / "
                               "MY_POTA_REF.\n\nYour official profile totals remain "
                               "unchanged.",
                  20, 98, 596, 178, UI_TYPE_BODY, UI_MUTED);
        snprintf(text, sizeof(text), "%u-%u of %u", v->row_count ? v->page * 6 + 1 : 0,
                 v->page * 6 + v->row_count, v->matched);
    }
    label(ui->page, text, 0, 9, 144, 28, UI_TYPE_BODY, UI_MUTED);
    lv_obj_t *previous = button(ui->page, "Previous", 146, 0, 112, page, (void *)(intptr_t)-1);
    lv_obj_t *next = button(ui->page, "Next", 270, 0, 112, page, (void *)(intptr_t)1);
    unsigned current_page = ui->contacts ? v->contact_page : v->page,
             total = ui->contacts ? v->contact_total : v->matched;
    if (!current_page)
        lv_obj_add_state(previous, LV_STATE_DISABLED);
    if ((current_page + 1) * PH_PAGE >= total)
        lv_obj_add_state(next, LV_STATE_DISABLED);
    if (v->has_selected) {
        const ph_park_t *p = &v->selected;
        label(ui->detail, p->reference, 0, 0, 328, 36, UI_TYPE_PAGE, UI_AMBER);
        lv_obj_t *name = label(ui->detail, p->name[0] ? p->name : p->reference, 0, 34, 328, 0,
                               UI_TYPE_SECTION, UI_TEXT);
        lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(name, LV_SIZE_CONTENT);
        lv_obj_update_layout(name);
        int reference_y = 38 + lv_obj_get_height(name);
        label(ui->detail, p->region[0] ? p->region : "Region not supplied", 0, reference_y, 328, 25,
              UI_TYPE_BODY, UI_MUTED);
        int map_y = reference_y + 25;
        map(ui->detail, 0, map_y, 328, 90, false);
        int details_y = map_y + 96;
        if (account) {
            label(ui->detail, "OFFICIAL PARK SUMMARY", 16, details_y, 322, 24, UI_TYPE_CAPTION,
                  UI_MUTED);
            if (p->contacts_known)
                snprintf(text, sizeof(text), "POTA QSO credits: %u", p->contacts);
            else
                snprintf(text, sizeof(text), "QSO credits not supplied");
            label(ui->detail, text, 16, details_y + 29, 322, 36, UI_TYPE_BODY, UI_TEXT);
        } else {
            char first[24], last[24];
            date(first, sizeof(first), p->first);
            date(last, sizeof(last), p->last);
            label(ui->detail, "First observed", 0, details_y, 158, 18, UI_TYPE_SMALL, UI_MUTED);
            label(ui->detail, "Last observed", 170, details_y, 158, 18, UI_TYPE_SMALL, UI_MUTED);
            label(ui->detail, first, 0, details_y + 18, 158, 23, UI_TYPE_BODY, UI_TEXT);
            label(ui->detail, last, 170, details_y + 18, 158, 23, UI_TYPE_BODY, UI_TEXT);
            if (!v->summary_only && v->selected.contacts)
                button(ui->detail, ui->contacts ? "Back to parks" : "View contacts", 16,
                       details_y + 44, 312, contacts, NULL);
            else {
                if (official && v->selected_modes_known)
                    snprintf(text, sizeof(text), "CW %u / Data %u / Phone %u",
                             v->selected_mode_counts[0], v->selected_mode_counts[1],
                             v->selected_mode_counts[2]);
                else
                    snprintf(text, sizeof(text), "Contact records not loaded");
                label(ui->detail, text, 16, details_y + 55, 322, 36, UI_TYPE_BODY, UI_MUTED);
            }
        }
    } else {
        label(ui->detail, "Select a park from the list", 16, 64, 322, 58, UI_TYPE_BODY, UI_MUTED);
        label(ui->detail,
              "Names, regions and map points appear only when supplied. Summary "
              "totals never create individual QSO rows.",
              16, 145, 322, 128, UI_TYPE_BODY, UI_MUTED);
    }
    if (v->region_options[0]) {
        lv_dropdown_set_options(ui->regions, v->region_options);
        if (ui->query.region[0]) {
            unsigned n = 0;
            char options[768];
            snprintf(options, sizeof(options), "%s", v->region_options);
            char *save = NULL;
            for (char *p = strtok_r(options, "\n", &save); p; p = strtok_r(NULL, "\n", &save), n++)
                if (!strcmp(p, ui->query.region))
                    lv_dropdown_set_selected(ui->regions, n);
        }
    }
    if (ui->list_scroll)
        lv_obj_scroll_to_y(ui->list_scroll, ui->park_scroll, LV_ANIM_OFF);
    lv_obj_scroll_to_y(ui->detail, ui->detail_scroll, LV_ANIM_OFF);
    ui->rendered_contacts = ui->contacts;
    ui->updating = false;
}
static void tick(lv_timer_t *t) {
    (void)t;
    if (!ui)
        return;
    time_t now = time(NULL);
    struct tm utc;
    gmtime_r(&now, &utc);
    char stamp[24];
    snprintf(stamp, sizeof(stamp), "UTC %02d:%02d", utc.tm_hour, utc.tm_min);
    if (strcmp(lv_label_get_text(ui->clock), stamp))
        lv_label_set_text(ui->clock, stamp);
    if (ui->search_at && lv_tick_elaps(ui->search_at) > 650) {
        ui->search_at = 0;
        snprintf(ui->query.search, sizeof(ui->query.search), "%s",
                 lv_textarea_get_text(ui->search));
        ui->query.page = 0;
        ui->query.selected[0] = 0;
        request(false);
    }
    for (lv_indev_t *input = lv_indev_get_next(NULL); input; input = lv_indev_get_next(input))
        if (lv_indev_get_state(input) == LV_INDEV_STATE_PRESSED)
            return;
    if (ui->query.source == PH_QRZ) {
        ph_sync_status_t sync;
        if (pota_history_sync_status(&sync)) {
            if (ui->query.metric >= 2 && sync.revision &&
                (sync.revision != ui->last_link || sync.metadata_revision != ui->last_metadata) &&
                !sync.busy) {
                ui->last_link = sync.revision;
                ui->last_metadata = sync.metadata_revision;
                request(false);
            }
            if (strcmp(lv_label_get_text(ui->notice), sync.message))
                lv_label_set_text(ui->notice, sync.message);
            char timing[80];
            int64_t remaining = sync.next_check - time(NULL);
            if (sync.fetching || sync.busy)
                snprintf(timing, sizeof(timing), "QRZ syncing / SD history retained");
            else if (sync.configured && remaining > 0)
                snprintf(timing, sizeof(timing), "QRZ next check %02lld:%02lld",
                         (long long)remaining / 60, (long long)remaining % 60);
            else
                snprintf(timing, sizeof(timing), "QRZ awaiting next worker check");
            if (strcmp(lv_label_get_text(ui->timing), timing))
                lv_label_set_text(ui->timing, timing);
        }
    }
    if (((ui->query.source == PH_POTA_PROFILE && ui->view.has_selected &&
          !ui->view.selected.coordinates) ||
         (ui->query.source == PH_POTA_ACCOUNT &&
          (!ui->view.loaded || ui->view.failed || ui->view.metadata_pending))) &&
        !ui->view.busy && lv_tick_elaps(ui->metadata_poll) > 30000) {
        ui->metadata_poll = lv_tick_get();
        request(false);
    }
    ph_view_t *next = &ui->scratch;
    if ((ui->query.source == PH_POTA_ACCOUNT ? pota_dx_parks_copy(next)
                                             : pota_history_copy(next)) &&
        next->revision != ui->applied && !next->busy && !strcmp(next->station, ui->query.station) &&
        next->source == ui->query.source && next->metric == ui->query.metric) {
        ui->view = *next;
        ui->applied = next->revision;
        ui->query.page = next->page;
        ui->query.contact_page = next->contact_page;
        if (next->has_selected) {
            snprintf(ui->query.selected, 20, "%s", next->selected.reference);
            ui->query.selected_role = next->selected.role;
        }
        render();
    }
}
static void create(const ph_query_t *q, const ph_view_t *v, lv_event_cb_t settings, bool fixture) {
    if (ui)
        lv_obj_delete(ui->root);
    ui = ui_alloc(1, sizeof(*ui));
    if (!ui)
        return;
    ui->query = *q;
    if (remembered_valid && !strcmp(remembered.station, q->station) &&
        remembered.metric == q->metric && remembered.source == q->source) {
        ui->park_scroll = remembered_park_scroll;
        ui->detail_scroll = remembered_detail_scroll;
    }
    ui->settings = settings;
    ui->fixture = fixture;
    if (v)
        ui->view = *v;
    ui->root = box(lv_layer_top(), 0, 0, 1024, 600, UI_PAGE_SURFACE);
    lv_obj_add_event_cb(ui->root, destroyed, LV_EVENT_DELETE, ui);
    lv_obj_t *wifi = ed_header(ui->root,
                               q->source == PH_POTA_ACCOUNT
                                   ? (q->role == PH_ACTIVATED ? "Parks Activated" : "Parks Hunted")
                                   : ph_metric_title(q->metric),
                               NULL, settings);
    lv_obj_set_x(lv_obj_get_parent(wifi), 910);
    ed_icon_button(ui->root, UI_ICON_CLOSE, 962, 5, close_page, NULL);
    if (q->metric == 9 || q->metric == 10)
        button(ui->root, "MY POTA", 395, 5, 130, close_page, NULL);
    button(ui->root, "?", 850, 6, 44, help, NULL);
    ui->clock = label(ui->root, "", 790, 22, 104, 24, UI_TYPE_CAPTION, UI_MUTED);
    lv_obj_add_flag(ui->clock, LV_OBJ_FLAG_HIDDEN);
    const char *names[] = {"UNIQUE PARKS", "AVAILABLE CONTACTS", "REGIONS"};
    for (unsigned i = 0; i < 3; i++) {
        ui_metric_t m = ed_metric(ui->root, 22 + i * 326, 61, 318, 65, names[i], "--", "", "",
                                  i ? UI_TEXT : UI_AMBER, true);
        ui->metrics[i] = m.value;
        ui->captions[i] = m.caption;
        if (i)
            editorial_rule(ui->root, 12 + i * 326, 63, 1, 70);
    }
    ui->search = lv_textarea_create(ui->root);
    lv_obj_set_pos(ui->search, 22, 163);
    lv_obj_set_size(ui->search, 382, 44);
    ui_theme_control(ui->search, 8);
    lv_obj_set_style_text_font(ui->search, ui_type_font(UI_TYPE_BODY), 0);
    lv_textarea_set_one_line(ui->search, true);
    lv_textarea_set_max_length(ui->search, 79);
    lv_textarea_set_placeholder_text(ui->search, "Search park name or reference...");
    lv_textarea_set_text(ui->search, q->search);
    lv_obj_add_event_cb(ui->search, search_event, LV_EVENT_ALL, NULL);
    ui->regions = lv_dropdown_create(ui->root);
    lv_obj_set_pos(ui->regions, 416, 163);
    lv_obj_set_size(ui->regions, 180, 44);
    lv_dropdown_set_options(ui->regions, "All regions");
    lv_obj_add_event_cb(ui->regions, region_change, LV_EVENT_VALUE_CHANGED, NULL);
    ui_theme_control(ui->regions, 8);
    ui->sort = lv_dropdown_create(ui->root);
    lv_obj_set_pos(ui->sort, 608, 163);
    lv_obj_set_size(ui->sort, 204, 44);
    lv_dropdown_set_options(ui->sort, q->source == PH_POTA_ACCOUNT
                                          ? "Park name\nReference\nPOTA QSO count"
                                          : "Last observed\nPark name\nReference\nContact count");
    lv_dropdown_set_selected(ui->sort, q->source == PH_POTA_ACCOUNT
                                           ? (q->sort >= PH_NAME ? q->sort - PH_NAME : 0)
                                           : q->sort);
    lv_obj_add_event_cb(ui->sort, sort_change, LV_EVENT_VALUE_CHANGED, NULL);
    ui_theme_control(ui->sort, 8);
    ui->map_button = button(ui->root, "List / Map", 824, 163, 178, toggle_map, NULL);
    editorial_rule(ui->root, 22, 132, 980, 1);
    ui->provenance = label(ui->root, "", 22, 136, 980, 25, UI_TYPE_BODY, UI_MUTED);
    ed_center(ui->provenance);
    editorial_rule(ui->root, 650, 217, 1, 283);
    editorial_rule(ui->root, 22, 506, 980, 1);
    editorial_rule(ui->root, 22, 571, 980, 1);
    ui->content = box(ui->root, 12, 217, 630, 286, UI_PAGE_SURFACE);
    ui->detail = box(ui->root, 674, 217, 328, 283, UI_PAGE_SURFACE);
    ed_scrollable(ui->detail);
    ui->page = ed_box(ui->root, 22, 518, 610, 44);
    ui->footer = label(ui->root, "", 22, 578, 610, 22, UI_TYPE_SMALL, UI_MUTED);
    ui->timing = label(ui->root, "", 650, 578, 352, 22, UI_TYPE_SMALL, UI_MUTED);
    lv_obj_set_style_text_align(ui->timing, LV_TEXT_ALIGN_RIGHT, 0);
    ui->source = label(ui->root,
                       q->source == PH_POTA_ACCOUNT   ? "Official POTA"
                       : q->source == PH_POTA_PROFILE ? "POTA public records"
                                                      : "",
                       650, 528, 144, 25, UI_TYPE_SMALL, UI_MUTED);
    ui->source_picker = lv_dropdown_create(ui->root);
    lv_obj_set_pos(ui->source_picker, 642, 518);
    lv_obj_set_size(ui->source_picker, 152, 44);
    ui_theme_control(ui->source_picker, 8);
    lv_dropdown_set_options(ui->source_picker, "QRZ-linked log\nImported ADIF\nPark summary");
    lv_dropdown_set_selected(ui->source_picker, q->source == PH_LOCAL_ADIF     ? 1
                                                : q->source == PH_PARK_SUMMARY ? 2
                                                                               : 0);
    lv_obj_add_event_cb(ui->source_picker, source_changed, LV_EVENT_VALUE_CHANGED, NULL);
    ui->import_button = button(ui->root, "Refresh", 808, 518, 194, import_history, NULL);
    lv_obj_set_style_bg_color(ui->import_button, lv_color_hex(UI_CONTROL_SURFACE), 0);
    lv_obj_set_style_bg_opa(ui->import_button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui->import_button, 8, 0);
    ui->notice = label(ui->root, "", 22, 578, 610, 22, UI_TYPE_SMALL, UI_MUTED);
    lv_obj_add_flag(ui->footer, LV_OBJ_FLAG_HIDDEN);
    render();
    if (!fixture)
        ui->timer = lv_timer_create(tick, 250, NULL);
}
void pota_history_panel_show(const ph_query_t *q, const ph_view_t *v, lv_event_cb_t settings) {
    create(q, v, settings, true);
}
void pota_history_open(const char *station, unsigned metric, lv_event_cb_t settings) {
    ph_query_t q = {.metric = metric,
                    .source = (metric == 9 || metric == 10) ? PH_POTA_ACCOUNT
                              : metric < 2 || metric == 4   ? PH_POTA_PROFILE
                                                            : PH_QRZ,
                    .sort = metric == 3 ? PH_CONTACTS : PH_LAST,
                    .role = metric == 5 || metric == 10 || metric == 4 ? PH_ACTIVATED
                            : metric == 6                              ? PH_BOTH
                                                                       : PH_HUNTED,
                    .geography = metric == 7   ? 1
                                 : metric == 8 ? 2
                                               : 0,
                    .map = false};
    snprintf(q.station, 20, "%s", station);
    if (remembered_valid && !strcmp(remembered.station, station) && remembered.metric == metric)
        q = remembered;
    if (metric == 9 || metric == 10) {
        if (q.source != PH_POTA_ACCOUNT) {
            q.page = q.contact_page = 0;
            q.region[0] = 0;
            q.selected[0] = 0;
        }
        if (q.sort == PH_LAST)
            q.sort = PH_NAME;
        q.source = PH_POTA_ACCOUNT;
        q.geography = 0;
        q.role = metric == 10 ? PH_ACTIVATED : PH_HUNTED;
        q.contact_page = 0;
        q.selected_date = 0;
    }
    create(&q, NULL, settings, false);
    request(false);
}

bool pota_history_panel_active(void) { return ui != NULL; }
