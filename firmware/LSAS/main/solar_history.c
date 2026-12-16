#include "solar_history.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define SH_MAGIC 0x534F4C48U
void sh_init(sh_archive_t *a) {
    memset(a, 0, sizeof(*a));
    a->magic = SH_MAGIC;
    a->version = 1;
}
bool sh_archive_valid(const sh_archive_t *a) {
    if (!a || a->magic != SH_MAGIC || a->version != 1 || a->count > SH_RECORDS)
        return false;
    for (unsigned i = 0; i < a->count; i++) {
        const sh_record_t *r = &a->rows[i];
        if (r->metric >= SH_METRICS || r->quality < SH_OBSERVATION ||
            r->quality > SH_PROVIDER_ISSUE || !memchr(r->category, 0, sizeof(r->category)) ||
            (!isfinite(r->value) && !r->category[0]) || r->interval_seconds > 86400 ||
            r->observed_utc < 1704067200 || r->retrieved_utc < 1704067200)
            return false;
    }
    return true;
}
void sh_prune(sh_archive_t *a, int64_t now) {
    if (now < 1704067200)
        return;
    unsigned n = 0;
    for (unsigned i = 0; i < a->count && i < SH_RECORDS; i++)
        if (a->rows[i].observed_utc >= now - SH_RETENTION_SECONDS)
            a->rows[n++] = a->rows[i];
    if (n != a->count) {
        a->count = n;
        a->revision++;
    }
}
bool sh_offer(sh_archive_t *a, const sh_record_t *r, int64_t now) {
    if (!a || !r || r->metric >= SH_METRICS || now < 1704067200 ||
        r->observed_utc < now - SH_RETENTION_SECONDS || r->observed_utc > now + 300 ||
        r->retrieved_utc < 1704067200 ||
        (r->quality < SH_OBSERVATION || r->quality > SH_PROVIDER_ISSUE) ||
        r->interval_seconds > 86400 || (!isfinite(r->value) && !r->category[0]) ||
        !memchr(r->category, 0, sizeof(r->category)))
        return false;
    if (!a->collected_since)
        a->collected_since = r->retrieved_utc;
    sh_prune(a, now);
    for (unsigned i = 0; i < a->count; i++)
        if (a->rows[i].metric == r->metric && a->rows[i].source == r->source &&
            a->rows[i].observed_utc == r->observed_utc) {
            if ((a->rows[i].value == r->value ||
                 (!isfinite(a->rows[i].value) && !isfinite(r->value))) &&
                !strcmp(a->rows[i].category, r->category) &&
                a->rows[i].interval_seconds == r->interval_seconds &&
                a->rows[i].quality == r->quality)
                return false;
            a->rows[i] = *r;
            a->revision++;
            return true;
        }
    if (a->count == SH_RECORDS) {
        unsigned oldest = 0;
        for (unsigned i = 1; i < a->count; i++)
            if (a->rows[i].observed_utc < a->rows[oldest].observed_utc)
                oldest = i;
        a->rows[oldest] = a->rows[--a->count];
    }
    a->rows[a->count++] = *r;
    a->revision++;
    return true;
}
static int compare(const void *a, const void *b) {
    const sh_record_t *x = a, *y = b;
    return (x->observed_utc > y->observed_utc) - (x->observed_utc < y->observed_utc);
}
#include <stdlib.h>
void sh_query(const sh_archive_t *a, unsigned m, unsigned days, int64_t now, sh_view_t *v) {
    memset(v, 0, sizeof(*v));
    v->metric = m;
    v->days = days == 1 ? 1 : 7;
    v->now = now;
    v->clock_valid = now >= 1704067200;
    v->latest = v->low = v->high = NAN;
    if (!a)
        return;
    v->revision = a->revision;
    v->collected_since = a->collected_since;
    if (!v->clock_valid) {
        snprintf(v->message, sizeof(v->message),
                 "Waiting for a valid clock; retained data is unchanged");
        return;
    }
    int64_t cut = now - v->days * 86400LL;
    for (unsigned i = 0; i < a->count && i < SH_RECORDS; i++) {
        const sh_record_t *r = &a->rows[i];
        if (r->metric != m || r->observed_utc < cut || r->observed_utc > now + 300)
            continue;
        v->total++;
        if (v->count < SH_VIEW_POINTS)
            v->points[v->count++] = *r;
        else {
            unsigned oldest = 0;
            for (unsigned j = 1; j < v->count; j++)
                if (v->points[j].observed_utc < v->points[oldest].observed_utc)
                    oldest = j;
            if (r->observed_utc > v->points[oldest].observed_utc)
                v->points[oldest] = *r;
        }
    }
    qsort(v->points, v->count, sizeof(v->points[0]), compare);
    v->partial = v->total > v->count;
    for (unsigned i = 0; i < v->count; i++) {
        const sh_record_t *r = &v->points[i];
        if (!i)
            v->first = r->observed_utc;
        v->last = r->observed_utc;
        if (isfinite(r->value)) {
            if (!isfinite(v->high) || r->value > v->high)
                v->high = r->value;
            if (!isfinite(v->low) || r->value < v->low)
                v->low = r->value;
        }
        v->latest = r->value;
        snprintf(v->latest_category, sizeof(v->latest_category), "%s", r->category);
    }
    snprintf(v->message, sizeof(v->message),
             v->count ? "%u actual observations / local SD history / gaps retained"
                      : "Collecting history; no observations in this period",
             v->count);
}
