#include "logbook_stats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "logbook_storage.h"

static uint64_t text_hash(const char *first, const char *second)
{
    uint64_t hash = 1469598103934665603ULL;
    const char *parts[] = {first, second};
    for (unsigned p = 0; p < 2; ++p)
        for (const unsigned char *c = (const unsigned char *)(parts[p] ? parts[p] : ""); *c; ++c) {
            hash ^= *c; hash *= 1099511628211ULL;
        }
    return hash ? hash : 1;
}

static size_t set_capacity(size_t count)
{
    size_t result = 64;
    while (result < count * 2U + 1U) result <<= 1;
    return result;
}

static bool set_insert(uint64_t *set, size_t capacity, uint64_t key)
{
    size_t slot = (size_t)(key ^ (key >> 32)) & (capacity - 1);
    for (size_t i = 0; i < capacity; ++i) {
        if (!set[slot]) { set[slot] = key; return true; }
        if (set[slot] == key) return false;
        slot = (slot + 1) & (capacity - 1);
    }
    return false;
}

static void bucket_add(logbook_bucket_stat_t *buckets, uint8_t *count,
                       size_t capacity, const char *name)
{
    if (!name || !name[0]) return;
    for (uint8_t i = 0; i < *count; ++i)
        if (!strcasecmp(buckets[i].name, name)) { buckets[i].count++; return; }
    if (*count < capacity) {
        strlcpy(buckets[*count].name, name, sizeof(buckets[*count].name));
        buckets[*count].count = 1; (*count)++;
    }
}

static void entity_add(logbook_stats_t *stats, const logbook_qso_t *qso)
{
    if (qso->dxcc <= 0 && !qso->country[0]) return;
    for (uint16_t i = 0; i < stats->entity_count; ++i)
        if ((qso->dxcc > 0 && stats->entities[i].dxcc == qso->dxcc) ||
            (qso->dxcc <= 0 && !strcasecmp(stats->entities[i].country, qso->country))) {
            stats->entities[i].count++; return;
        }
    if (stats->entity_count >= LOGBOOK_ENTITY_MAX) return;
    logbook_entity_stat_t *entity = &stats->entities[stats->entity_count++];
    entity->dxcc = qso->dxcc; entity->count = 1;
    strlcpy(entity->country, qso->country[0] ? qso->country : "Unknown entity",
            sizeof(entity->country));
    strlcpy(entity->continent, qso->continent, sizeof(entity->continent));
}

static uint64_t qso_sort_value(const logbook_qso_t *qso)
{
    return (uint64_t)qso->qso_date * 1000000ULL + qso->time_on;
}

static void recent_add(logbook_stats_t *stats, const logbook_qso_t *qso)
{
    unsigned position = stats->recent_count;
    uint64_t value = qso_sort_value(qso);
    for (unsigned i = 0; i < stats->recent_count; ++i) {
        uint64_t other = (uint64_t)stats->recent[i].qso_date * 1000000ULL +
                         stats->recent[i].time_on;
        if (value > other) { position = i; break; }
    }
    if (position >= LOGBOOK_RECENT_MAX) return;
    unsigned end = stats->recent_count < LOGBOOK_RECENT_MAX ? stats->recent_count : LOGBOOK_RECENT_MAX - 1;
    for (unsigned i = end; i > position; --i) stats->recent[i] = stats->recent[i - 1];
    logbook_qso_summary_t *summary = &stats->recent[position]; memset(summary, 0, sizeof(*summary));
    strlcpy(summary->call, qso->call, sizeof(summary->call));
    strlcpy(summary->band, qso->band, sizeof(summary->band));
    strlcpy(summary->mode, qso->mode, sizeof(summary->mode));
    strlcpy(summary->country, qso->country, sizeof(summary->country));
    summary->qso_date = qso->qso_date; summary->time_on = qso->time_on;
    if (stats->recent_count < LOGBOOK_RECENT_MAX) stats->recent_count++;
}

esp_err_t logbook_stats_rebuild(logbook_stats_t *stats)
{
    if (!stats) return ESP_ERR_INVALID_ARG;
    logbook_iterator_t iterator;
    esp_err_t result = logbook_storage_begin_read(&iterator);
    if (result != ESP_OK) return result;
    size_t capacity = set_capacity(iterator.remaining);
    uint64_t *calls = heap_caps_calloc(capacity, sizeof(uint64_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint64_t *grids = heap_caps_calloc(capacity, sizeof(uint64_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!calls || !grids) {
        free(calls); free(grids); logbook_storage_end_read(&iterator);
        return ESP_ERR_NO_MEM;
    }
    uint32_t generation = stats->generation + 1; memset(stats, 0, sizeof(*stats));
    stats->schema_version = LOGBOOK_STATS_SCHEMA; stats->generation = generation; stats->generated_at_utc = time(NULL);
    time_t now = time(NULL); struct tm local; gmtime_r(&now, &local);
    uint32_t today = (uint32_t)(local.tm_year + 1900) * 10000U +
                     (uint32_t)(local.tm_mon + 1) * 100U + local.tm_mday;
    bool dxcc_seen[1024] = {0}; logbook_qso_t qso;
    while (logbook_storage_next(&iterator, &qso)) {
        stats->total_qsos++;
        if (qso.qso_date == today) stats->qsos_today++;
        if (set_insert(calls, capacity, text_hash(qso.call, NULL))) stats->unique_callsigns++;
        if (qso.grid[0] && set_insert(grids, capacity, text_hash(qso.grid, NULL))) stats->unique_grids++;
        int state = logbook_us_state_index(&qso);
        if (state >= 0 && !stats->state_qsos[state]++) stats->unique_states++;
        if (qso.grid[0]) {
            uint16_t i = 0;
            for (; i < stats->grid_count; ++i)
                if (!strcasecmp(stats->grids[i].name, qso.grid)) { stats->grids[i].count++; break; }
            if (i == stats->grid_count && i < LOGBOOK_GRID_BUCKETS) {
                strlcpy(stats->grids[i].name, qso.grid, sizeof(stats->grids[i].name));
                stats->grids[i].count = 1; stats->grid_count++;
            }
        }
        if (qso.dxcc > 0 && qso.dxcc < (int)(sizeof(dxcc_seen))) {
            if (!dxcc_seen[qso.dxcc]) { dxcc_seen[qso.dxcc] = true; stats->unique_dxcc++; }
        }
        logbook_continent_t continent = logbook_continent_from_code(qso.continent);
        if (continent < LOGBOOK_CONTINENT_COUNT) stats->continent_counts[continent]++;
        entity_add(stats, &qso);
        bucket_add(stats->bands, &stats->band_count, LOGBOOK_BAND_BUCKETS, qso.band);
        bucket_add(stats->modes, &stats->mode_count, LOGBOOK_MODE_BUCKETS, qso.submode[0] ? qso.submode : qso.mode);
        recent_add(stats, &qso);
    }
    logbook_storage_end_read(&iterator); free(calls); free(grids);
    return logbook_storage_save_stats(stats);
}
