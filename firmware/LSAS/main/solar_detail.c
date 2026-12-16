#include "solar_detail.h"
#include "editorial_widget_fonts.h"
#include "editorial_widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define alloc(n) heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define alloc(n) calloc(1, n)
#endif
static const char *titles[] = {"F10.7 SOLAR FLUX",    "PLANETARY Kp",    "RUNNING a INDEX",
                               "X-RAY / FLARE CLASS", "SOLAR WIND",      "MAGNETIC FIELD Bt",
                               "RADIO BLACKOUT",      "RADIATION STORM", "GEOMAGNETIC STORM"};
static const char *units[] = {
    "SFU",          "Index · scale 0–9",    "Provider running a", "Class A / B / C / M / X",
    "km/s",         "nT · total magnitude", "R scale · 0–5",      "S scale · 0–5",
    "G scale · 0–5"};
static const char *meaning[] = {
    "Solar radio emission at 2800 MHz is a useful proxy for solar activity and the ultraviolet "
    "energy that influences the ionosphere.",
    "Kp summarizes global geomagnetic disturbance on a 0–9 scale.",
    "The NOAA feed labels this value a_running. It is a running equivalent-amplitude estimate "
    "accompanying Kp, not a definitive daily A or Ap index.",
    "GOES X-ray classes describe measured solar X-ray activity. The current class and a recent "
    "flare's peak describe different moments.",
    "Speed of the plasma flow measured upstream of Earth. Speed is one part of the solar-wind "
    "environment, not a storm prediction by itself.",
    "Bt is the total interplanetary magnetic-field magnitude. It is not the signed north–south "
    "component Bz and cannot tell you whether the field is southward.",
    "The NOAA R scale communicates solar X-ray radio-blackout severity. Effects depend on daylight "
    "and the radio path.",
    "The NOAA S scale communicates solar energetic-particle storm severity, with effects "
    "especially relevant to polar paths and space operations.",
    "The NOAA G scale communicates geomagnetic-storm severity. It is a severity category, not a "
    "direct measurement of HF signal strength."};
static const char *scale[] = {
    "Reported in solar flux units (SFU); 1 SFU is 10^-22 W/m²/Hz. Use the reported observation "
    "time. There is no universal band-opening threshold.",
    "Higher values mean greater disturbance. Kp 5 and above indicates geomagnetic storm "
    "conditions.",
    "Do not interpret every retrieval as another daily measurement. The history keeps the "
    "provider's timestamp and identifies the running estimate explicitly.",
    "Classes increase A, B, C, M, X; the number orders values within each class. This chart is "
    "categorical. No invented linear flux is plotted from class strings.",
    "Reported in km/s. Faster wind can contribute to disturbance, but magnetic-field direction, "
    "duration and coupling also matter.",
    "Reported in nT. A larger magnitude does not imply southward Bz. Read together with Kp and "
    "wind speed; this feed alone does not provide the full vector.",
    "0: none, 1: minor, 2: moderate, 3: strong, 4: severe, 5: extreme. This is the reported R "
    "category, not a prediction of a particular contact.",
    "0: none through 5: extreme. Particle effects vary with location and system; a category does "
    "not mean every HF path is unavailable.",
    "G1 begins at Kp 5. Categories run from 0: none through 5: extreme; regional conditions can "
    "differ from a planetary index."};
static const char *station[] = {
    "Compare with daylight, season, band activity and path reports. Flux alone does not guarantee "
    "a usable HF circuit.",
    "Use alongside band reports and other solar measurements. It is not a band-opening forecast.",
    "Use as context for disturbance and fading, alongside Kp and actual reports. It does not "
    "identify which path will work.",
    "Strong flares can weaken sunlit-side HF. The flare peak is historical context and is not "
    "necessarily the current X-ray class.",
    "Combine with Kp and magnetic data. This screen does not calculate an arrival time or "
    "guarantee auroral propagation.",
    "Avoid treating Bt as Bz. A magnitude alone cannot establish geomagnetic coupling or guarantee "
    "auroral activity.",
    "HF effects mainly concern the sunlit side of Earth. Frequency, illumination and path "
    "determine the experience.",
    "Treat this as environmental context. It does not establish local RF conditions or a "
    "satellite's availability.",
    "Compare with current reports and location. Aurora and HF effects are not spatially uniform."};
typedef struct {
    lv_obj_t *root, *plot, *current, *latest, *interval, *period, *subtitle, *selection, *footer,
        *stats[3], *stat_captions[3], *buttons[2], *axis[5], *times[7];
    lv_timer_t *timer;
    solar_snapshot_t snapshot;
    sh_view_t data, scratch;
    unsigned metric, days;
    bool fixture;
} panel_t;
static panel_t *view;
static void changed(lv_obj_t *o, const char *s) {
    if (strcmp(lv_label_get_text(o), s))
        lv_label_set_text(o, s);
}
static void stamp(char *out, size_t n, int64_t t) {
    if (t < 1704067200) {
        snprintf(out, n, "Observation time not supplied");
        return;
    }
    time_t at = t;
    struct tm u;
    gmtime_r(&at, &u);
    strftime(out, n, "%b %d · %H:%M UTC", &u);
}
static int class_row(const char *s) {
    const char *p = strchr("ABCMX", s && s[0] ? s[0] : '?');
    return p ? (int)(p - "ABCMX") : -1;
}
static void value(char *s, size_t n, unsigned m, float f, const char *category) {
    if (m == 3) {
        snprintf(s, n, "%s", category && category[0] ? category : "--");
        return;
    }
    if (!isfinite(f)) {
        snprintf(s, n, "--");
        return;
    }
    if (m == 1 || m == 5)
        snprintf(s, n, "%.1f", f);
    else if (m >= 6)
        snprintf(s, n, "%c%.0f", "RSG"[m - 6], f);
    else
        snprintf(s, n, "%.0f", f);
}
static void draw(lv_event_t *e) {
    panel_t *p = lv_event_get_user_data(e);
    const sh_view_t *v = &p->data;
    if (!v->count || !v->clock_valid)
        return;
    lv_area_t a;
    lv_obj_get_coords(p->plot, &a);
    lv_layer_t *l = lv_event_get_layer(e);
    int x0 = a.x1 + 42, y0 = a.y1 + 18, w = 560, h = 148;
    int64_t period = p->days * 86400LL, cut = v->now - period;
    float max = p->metric == 1 ? 9 : p->metric >= 6 ? 5 : fmaxf(1, v->high * 1.12f);
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_opa = LV_OPA_COVER;
    for (unsigned i = 0; i < v->count; i++) {
        const sh_record_t *o = &v->points[i];
        double tx = (double)(o->observed_utc - cut) / period;
        if (tx < 0 || tx > 1)
            continue;
        int x = x0 + lround(tx * w);
        int width =
            o->interval_seconds ? LV_MAX(2, (int)((int64_t)o->interval_seconds * w / period)) : 4;
        if (o->interval_seconds && width > 2)
            width--;
        width = LV_MIN(width, x0 + w - x + 1);
        if (width < 1)
            continue;
        int top, bottom = y0 + h;
        if (p->metric == 3) {
            int band = class_row(o->category);
            if (band < 0)
                continue;
            top = y0 + h - 24 - band * 28;
            bottom = top + 17;
            width = 5;
        } else {
            if (!isfinite(o->value))
                continue;
            top = y0 + h - lroundf(LV_CLAMP(0.0f, o->value / max, 1.0f) * h);
        }
        r.bg_color = lv_color_hex(p->metric == 1 && o->value >= 5 ? UI_AMBER : UI_MINT);
        lv_area_t b = {x, top, LV_MIN(x + width - 1, x0 + w), bottom};
        lv_draw_rect(l, &r, &b);
    }
    if (p->metric == 1) {
        r.bg_color = lv_color_hex(UI_AMBER);
        int y = y0 + h - lroundf(5.f / 9 * h);
        for (int x = x0; x < x0 + w; x += 12) {
            lv_area_t b = {x, y, LV_MIN(x + 7, x0 + w), y + 1};
            lv_draw_rect(l, &r, &b);
        }
    }
}
static void destroyed(lv_event_t *e) {
    panel_t *p = lv_event_get_user_data(e);
    if (p->timer)
        lv_timer_delete(p->timer);
    if (view == p)
        view = NULL;
    free(p);
}
static void close_page(lv_event_t *e) {
    (void)e;
    if (view)
        lv_obj_delete(view->root);
}
static void update(panel_t *p) {
    char s[192], when[64];
    sh_view_t *v = &p->data;
    unsigned m = p->metric;
    float latest = v->latest;
    const char *category = v->latest_category;
    int64_t at = v->last;
    uint32_t interval = 0;
    unsigned quality = 0;
    if (v->count) {
        interval = v->points[v->count - 1].interval_seconds;
        quality = v->points[v->count - 1].quality;
    } else if (p->snapshot.valid_metrics & (1U << m)) {
        const solar_snapshot_t *s = &p->snapshot;
        const float f[] = {
            s->solar_flux,       s->kp_index,       s->a_index,        NAN,
            s->solar_wind_speed, s->magnetic_field, s->radio_blackout, s->radiation_storm,
            s->geomagnetic_storm};
        latest = f[m];
        category = s->xray_class;
        at = s->observations[m].observed_utc;
        interval = s->observations[m].interval_seconds;
        quality = s->observations[m].quality;
    }
    value(s, sizeof(s), m, latest, category);
    changed(p->current, s);
    if (m != 3) {
        lv_obj_set_style_text_font(p->current, &ed_hero_number_font, 0);
        ed_fit(p->current);
    }
    changed(p->latest, quality == SH_ESTIMATE         ? "LATEST ESTIMATE"
                       : quality == SH_PROVIDER_ISSUE ? "LATEST ISSUED CATEGORY"
                       : v->count                     ? "LATEST RETAINED VALUE"
                                                      : "LATEST FEED VALUE");
    stamp(when, sizeof(when), at);
    if (interval && at) {
        char end[24];
        time_t finish = at + interval;
        struct tm u;
        gmtime_r(&finish, &u);
        strftime(end, sizeof(end), "%H:%M UTC", &u);
        size_t len = strlen(when);
        if (len >= 4 && !strcmp(when + len - 4, " UTC"))
            when[len - 4] = 0;
        snprintf(s, sizeof(s), "%s–%s", when, end);
    } else
        snprintf(s, sizeof(s), "%s", when);
    changed(p->interval, s);
    snprintf(s, sizeof(s), "%s history", p->days == 1 ? "24-hour" : "7-day");
    changed(p->period, s);
    changed(p->subtitle, m == 1   ? "Three-hour estimates · locally retained"
                         : m == 3 ? "Recorded classes · categorical samples"
                                  : "Provider-timestamped samples · gaps retained");
    value(s, sizeof(s), m, v->latest, v->latest_category);
    changed(p->stats[0], s);
    if (m == 3) {
        const char *high = "--";
        int rank = -1;
        double coefficient = -1;
        for (unsigned i = 0; i < v->count; i++) {
            int k = class_row(v->points[i].category);
            double c = atof(v->points[i].category + 1);
            if (k > rank || (k == rank && c > coefficient)) {
                rank = k;
                coefficient = c;
                high = v->points[i].category;
            }
        }
        changed(p->stats[1], high);
    } else {
        value(s, sizeof(s), m, v->high, NULL);
        changed(p->stats[1], s);
    }
    if (v->count) {
        int64_t span = v->last - v->first;
        snprintf(s, sizeof(s), "%lldd %lldh", span / 86400, (span % 86400) / 3600);
    } else
        snprintf(s, sizeof(s), "--");
    changed(p->stats[2], s);
    changed(p->stat_captions[1], p->days == 1 ? "24-HOUR HIGH" : "7-DAY HIGH");
    for (unsigned i = 0; i < 3; i++)
        ed_fit(p->stats[i]);
    for (unsigned i = 0; i < (m == 3 ? 5U : 4U); i++) {
        if (m == 3) {
            snprintf(s, sizeof(s), "%c", "XMCBA"[i]);
        } else {
            float max = m == 1 ? 9 : m >= 6 ? 5 : fmaxf(1, v->high * 1.12f);
            if (!isfinite(max))
                max = 1;
            snprintf(s, sizeof(s), "%.0f", max * (3 - i) / 3);
        }
        changed(p->axis[i], s);
    }
    for (unsigned i = 0; i < 7; i++) {
        int64_t period = p->days * 86400LL, cut = v->now - period,
                step = p->days == 1 ? 14400 : 86400, first = (cut + step - 1) / step * step;
        time_t t = first + i * step;
        bool visible = v->clock_valid && t <= v->now;
        lv_obj_set_flag(p->times[i], LV_OBJ_FLAG_HIDDEN, !visible);
        if (visible) {
            struct tm u;
            gmtime_r(&t, &u);
            strftime(s, sizeof(s), p->days == 1 ? "%H:%M" : "%b %d\nUTC", &u);
            changed(p->times[i], s);
            int x = 42 + (int64_t)(t - cut) * 560 / period;
            lv_obj_set_x(p->times[i], LV_CLAMP(0, x - 43, 526));
        }
    }
    if (!v->count) {
        if (v->collected_since) {
            stamp(when, sizeof(when), v->collected_since);
            snprintf(s, sizeof(s), "Collecting history since %s", when);
        } else
            snprintf(s, sizeof(s), "No retained observations in this period");
        changed(p->selection, s);
    }
    if (v->failed || !v->clock_valid)
        changed(p->footer, v->message);
    else {
        snprintf(s, sizeof(s), "NOAA SWPC · %u observations · %s · UTC / gaps retained", v->count,
                 v->sd_available ? "Local SD history" : "Current session / SD pending");
        if (m != 1 && m != 2 && v->collected_since &&
            v->now - v->collected_since < (int64_t)p->days * 86400) {
            char since[64];
            stamp(since, sizeof(since), v->collected_since);
            snprintf(s, sizeof(s), "NOAA SWPC · %u observations · Collecting since %s · %s",
                     v->count, since, v->sd_available ? "Local SD history" : "Current session");
        }
        changed(p->footer, s);
    }
    lv_obj_set_state(p->buttons[0], LV_STATE_CHECKED, p->days == 1);
    lv_obj_set_state(p->buttons[1], LV_STATE_CHECKED, p->days == 7);
    lv_obj_invalidate(p->plot);
}
static void period(lv_event_t *e) {
    if (!view)
        return;
    view->days = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    view->data.loading = true;
    changed(view->period, view->days == 1 ? "Loading 24-hour history…" : "Loading 7-day history…");
    changed(view->footer, "Loading retained observations / previous period retained until ready");
    solar_history_request(view->metric, view->days);
    lv_obj_set_state(view->buttons[0], LV_STATE_CHECKED, view->days == 1);
    lv_obj_set_state(view->buttons[1], LV_STATE_CHECKED, view->days == 7);
}
static void selected(lv_event_t *e) {
    panel_t *p = lv_event_get_user_data(e);
    if (!p->data.count)
        return;
    lv_indev_t *i = lv_indev_active();
    if (!i)
        return;
    lv_point_t point;
    lv_indev_get_point(i, &point);
    lv_area_t a;
    lv_obj_get_coords(p->plot, &a);
    int64_t target =
        p->data.now - p->days * 86400LL + (int64_t)(point.x - a.x1 - 42) * p->days * 86400 / 560;
    unsigned best = 0;
    for (unsigned j = 1; j < p->data.count; j++)
        if (llabs(p->data.points[j].observed_utc - target) <
            llabs(p->data.points[best].observed_utc - target))
            best = j;
    sh_record_t *r = &p->data.points[best];
    char val[32], when[64], text[192];
    value(val, sizeof(val), p->metric, r->value, r->category);
    stamp(when, sizeof(when), r->observed_utc);
    char retrieved[24] = "unknown";
    if (r->retrieved_utc >= 1704067200) {
        time_t at = r->retrieved_utc;
        struct tm utc;
        gmtime_r(&at, &utc);
        strftime(retrieved, sizeof(retrieved), "%m/%d %H:%MZ", &utc);
    }
    snprintf(text, sizeof(text), "%s · %s · Rx %s · %s", when, val, retrieved,
             r->quality == SH_ESTIMATE         ? "estimate"
             : r->quality == SH_PROVIDER_ISSUE ? "issued category"
                                               : "observation");
    changed(p->selection, text);
}
void solar_detail_update(const sh_view_t *next) {
    panel_t *p = view;
    if (p && next && next->metric == p->metric && next->days == p->days &&
        (next->revision != p->data.revision || next->days != p->data.days)) {
        p->data = *next;
        update(p);
    }
}
static void poll(lv_timer_t *t) {
    panel_t *p = lv_timer_get_user_data(t);
    sh_view_t *next = &p->scratch;
    if (solar_history_copy(next))
        solar_detail_update(next);
}
static int explanation(lv_obj_t *p, const char *heading, const char *body, int y) {
    ed_text(p, heading, UI_TYPE_SECTION, UI_TEXT, 0, y, 304, 32);
    lv_obj_t *t = ed_text(p, body, UI_TYPE_BODY, UI_MUTED, 0, y + 31, 304, 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(t, 2, 0);
    lv_obj_set_height(t, LV_SIZE_CONTENT);
    lv_obj_update_layout(t);
    y += 35 + lv_obj_get_height(t) + 18;
    editorial_rule(p, 0, y - 10, 304, 1);
    return y;
}
static void create(unsigned m, const solar_snapshot_t *s, const sh_view_t *v, lv_event_cb_t menu,
                   lv_event_cb_t settings, bool fixture) {
    if (m >= SH_METRICS)
        return;
    if (view)
        lv_obj_delete(view->root);
    panel_t *p = alloc(sizeof(*p));
    if (!p)
        return;
    view = p;
    p->metric = m;
    p->days = v && v->days == 1 ? 1 : 7;
    p->fixture = fixture;
    if (s)
        p->snapshot = *s;
    if (v)
        p->data = *v;
    else {
        p->data.days = 7;
        p->data.metric = m;
        p->data.now = time(NULL);
        p->data.latest = p->data.high = p->data.low = NAN;
    }
    p->root = ed_box(lv_layer_top(), 0, 0, 1024, 600);
    ed_page(p->root);
    lv_obj_add_flag(p->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(p->root, destroyed, LV_EVENT_DELETE, p);
    lv_obj_t *wifi = ed_header(p->root, titles[m], menu, settings);
    lv_obj_set_x(lv_obj_get_parent(wifi), 910);
    ed_icon_button(p->root, UI_ICON_CLOSE, 962, 5, close_page, NULL);
    for (unsigned i = 0; i < lv_obj_get_child_count(p->root); i++) {
        lv_obj_t *h = lv_obj_get_child(p->root, i);
        if (lv_obj_check_type(h, &lv_label_class) && lv_obj_get_style_x(h, 0) == 94) {
            lv_label_set_text(h, titles[m]);
            lv_obj_set_width(h, 244);
            ui_text_fit(h, UI_TYPE_PAGE);
            break;
        }
    }
    editorial_rule(p->root, 350, 12, 1, 30);
    ed_text(p->root, "SOLAR CONDITIONS", UI_TYPE_BODY, UI_MUTED, 371, 14, 400, 29);
    lv_obj_t *current_area = ed_box(p->root, 24, 63, 145, 90);
    p->current = ed_text(current_area, "--", UI_TYPE_HERO, UI_MINT, 0, 0, 145, 90);
    ed_center(p->current);
    editorial_rule(p->root, 179, 67, 1, 72);
    p->latest = ed_text(p->root, "LATEST ESTIMATE", UI_TYPE_SECTION, UI_TEXT, 198, 67, 265, 30);
    p->interval = ed_text(p->root, "", UI_TYPE_CAPTION, UI_MUTED, 198, 100, 268, 27);
    ed_text(p->root, units[m], UI_TYPE_CAPTION, UI_MUTED, 198, 127, 268, 25);
    p->buttons[0] = ed_button(p->root, "24H", 480, 81, 72, 44, period, (void *)1);
    p->buttons[1] = ed_button(p->root, "7D", 564, 81, 72, 44, period, (void *)7);
    for (unsigned i = 0; i < 2; i++) {
        ed_button_emphasis(p->buttons[i]);
        lv_obj_set_style_bg_color(p->buttons[i], lv_color_hex(UI_CONTROL_SURFACE), 0);
        lv_obj_set_style_bg_opa(p->buttons[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(p->buttons[i], lv_color_hex(UI_SELECTED_SURFACE),
                                  LV_STATE_CHECKED);
        lv_obj_set_style_radius(p->buttons[i], 8, 0);
    }
    editorial_rule(p->root, 22, 157, 620, 1);
    p->period = ed_text(p->root, "7-day history", UI_TYPE_PAGE, UI_TEXT, 24, 164, 612, 39);
    p->subtitle = ed_text(p->root, "", UI_TYPE_BODY, UI_MUTED, 24, 205, 612, 27);
    p->plot = ed_box(p->root, 24, 232, 612, 225);
    lv_obj_add_event_cb(p->plot, draw, LV_EVENT_DRAW_MAIN, p);
    lv_obj_add_flag(p->plot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(p->plot, selected, LV_EVENT_SHORT_CLICKED, p);
    editorial_rule(p->plot, 42, 166, 560, 1);
    editorial_rule(p->plot, 42, 18, 1, 148);
    for (unsigned i = 0; i < (m == 3 ? 5U : 4U); i++) {
        p->axis[i] = ed_text(p->plot, "", UI_TYPE_CAPTION, UI_MUTED, 0,
                             m == 3 ? 26 + i * 28 : 10 + i * 49, 34, 24);
        lv_obj_set_style_text_align(p->axis[i], LV_TEXT_ALIGN_RIGHT, 0);
    }
    for (unsigned i = 0; i < 7; i++) {
        p->times[i] = ed_text(p->plot, "", UI_TYPE_SMALL, UI_MUTED, 26 + i * 86, 168, 86, 40);
        ed_center(p->times[i]);
    }
    ed_text(p->plot, "Observation", UI_TYPE_SMALL, UI_MINT, 16, 212, 134, 20);
    ed_text(p->plot, "Gaps remain empty", UI_TYPE_SMALL, UI_MUTED, 163, 212, 230, 20);
    if (m == 1)
        ed_text(p->plot, "Storm threshold · 5", UI_TYPE_CAPTION, UI_AMBER, 394, 60, 210, 23);
    p->selection = p->subtitle;
    editorial_rule(p->root, 22, 470, 620, 1);
    const char *names[] = {"LATEST", "7-DAY HIGH", "AVAILABLE"};
    for (unsigned i = 0; i < 3; i++) {
        ui_metric_t metric = ed_metric(p->root, 24 + i * 206, 473, 194, 90, names[i], "--", "", "",
                                       i == 1   ? UI_AMBER
                                       : i == 2 ? UI_TEXT
                                                : UI_MINT,
                                       false);
        p->stats[i] = metric.value;
        p->stat_captions[i] = metric.caption;
        if (i)
            editorial_rule(p->root, 16 + i * 206, 482, 1, 76);
    }
    editorial_rule(p->root, 658, 68, 1, 490);
    lv_obj_t *right = ed_box(p->root, 680, 69, 322, 488);
    ed_scrollable(right);
    int y = 0;
    y = explanation(right, "What it means", meaning[m], y);
    y = explanation(right, "Reading the scale", scale[m], y);
    y = explanation(right, "For your station", station[m], y);
    explanation(
        right, "About this history",
        "Only actual provider observations received by this panel are retained. Observation and "
        "retrieval times stay separate. Revised intervals replace the earlier estimate. Missing "
        "observations remain gaps. No past week is invented. SD writes run in a background worker.",
        y);
    editorial_rule(p->root, 22, 569, 980, 1);
    p->footer = ed_text(p->root, "", UI_TYPE_SMALL, UI_MUTED, 24, 577, 978, 22);
    update(p);
    if (!fixture) {
        solar_history_request(m, p->days);
        p->timer = lv_timer_create(poll, 250, p);
    }
}
void solar_detail_show(unsigned m, const solar_snapshot_t *s, const sh_view_t *v,
                       lv_event_cb_t menu, lv_event_cb_t settings) {
    create(m, s, v, menu, settings, true);
}
void solar_detail_open(unsigned m, const solar_snapshot_t *s, lv_event_cb_t menu,
                       lv_event_cb_t settings) {
    create(m, s, NULL, menu, settings, false);
}
