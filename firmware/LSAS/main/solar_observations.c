#include "solar_observations.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int64_t solar_parse_utc(const char *s) {
    if (!s)
        return 0;
    int y, m, d, h, n, sec, pos = 0;
    if (sscanf(s, "%d-%d-%dT%d:%d:%d%n", &y, &m, &d, &h, &n, &sec, &pos) != 6 &&
        sscanf(s, "%d-%d-%d %d:%d:%d%n", &y, &m, &d, &h, &n, &sec, &pos) != 6)
        return 0;
    const char *tail = s + pos;
    if (*tail == '.') {
        tail++;
        while (*tail >= '0' && *tail <= '9')
            tail++;
    }
    if (*tail == 'Z')
        tail++;
    if (*tail)
        return 0;
    if (y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1 || h < 0 || h > 23 || n < 0 || n > 59 ||
        sec < 0 || sec > 60)
        return 0;
    int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    lengths[1] += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    if (d > lengths[m - 1])
        return 0;
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yo = y - era * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t days = era * 146097 + (yo * 365 + yo / 4 - yo / 100 + dy) - 719468;
    return days * 86400 + h * 3600 + n * 60 + sec;
}
bool solar_number(const cJSON *row, const char *name, float *out) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(row, name);
    double n = NAN;
    if (cJSON_IsNumber(v))
        n = v->valuedouble;
    else if (cJSON_IsString(v) && v->valuestring[0]) {
        char *end;
        n = strtod(v->valuestring, &end);
        if (*end)
            n = NAN;
    }
    if (!isfinite(n))
        return false;
    *out = n;
    return true;
}
void solar_observation_stamp(solar_snapshot_t *s, unsigned metric, const cJSON *row,
                             uint32_t interval, uint8_t quality) {
    if (metric >= 9)
        return;
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(row, "time_tag");
    int64_t t = cJSON_IsString(v) ? solar_parse_utc(v->valuestring) : 0;
    s->observations[metric] = (solar_metric_stamp_t){
        .observed_utc = t, .interval_seconds = interval, .quality = t ? quality : 0};
}

bool solar_xray_valid(const char *s) {
    if (!s || !strchr("ABCMX", s[0]) || !s[0] || !s[1])
        return false;
    char *end;
    double n = strtod(s + 1, &end);
    return end != s + 1 && !*end && isfinite(n) && n >= 0;
}

unsigned solar_kp_records(const cJSON *rows, int64_t retrieved, sh_record_t *out,
                          unsigned capacity) {
    if (!cJSON_IsArray(rows) || !out || retrieved < 1704067200)
        return 0;
    unsigned count = 0, total = cJSON_GetArraySize(rows), first = total > 64 ? total - 64 : 0;
    for (unsigned i = first; i < total; i++) {
        const cJSON *r = cJSON_GetArrayItem(rows, i),
                    *t = cJSON_GetObjectItemCaseSensitive(r, "time_tag");
        int64_t observed = cJSON_IsString(t) ? solar_parse_utc(t->valuestring) : 0;
        if (!observed || observed < retrieved - SH_RETENTION_SECONDS || observed > retrieved + 300)
            continue;
        float value;
        if (count < capacity && solar_number(r, "Kp", &value) && value >= 0 && value <= 9)
            out[count++] = (sh_record_t){.observed_utc = observed,
                                         .retrieved_utc = retrieved,
                                         .interval_seconds = 10800,
                                         .metric = 1,
                                         .quality = SH_ESTIMATE,
                                         .source = 1,
                                         .value = value};
        if (count < capacity && solar_number(r, "a_running", &value) && value >= 0 && value < 1000)
            out[count++] = (sh_record_t){.observed_utc = observed,
                                         .retrieved_utc = retrieved,
                                         .metric = 2,
                                         .quality = SH_ESTIMATE,
                                         .source = 1,
                                         .value = value};
    }
    return count;
}
