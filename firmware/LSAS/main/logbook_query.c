#include "logbook_query.h"
#include <string.h>
#include <strings.h>

static void append_unique(char *list, size_t size, const char *value)
{
    if (!value || !value[0]) return;
    size_t length = strlen(value);
    for (const char *entry = list; *entry;) {
        const char *end = strstr(entry, "  ");
        size_t entry_length = end ? (size_t)(end - entry) : strlen(entry);
        if (entry_length == length && !strncasecmp(entry, value, length)) return;
        if (!end) break;
        entry = end + 2;
    }
    if (list[0]) strlcat(list, "  ", size);
    strlcat(list, value, size);
}

static uint64_t stamp_of(const logbook_qso_t *qso)
{
    return (uint64_t)qso->qso_date * 1000000ULL + qso->time_on;
}

static int compare(uint64_t stamp, uint64_t key, uint64_t other_stamp, uint64_t other_key)
{
    if (stamp != other_stamp) return stamp > other_stamp ? 1 : -1;
    return key == other_key ? 0 : key > other_key ? 1 : -1;
}

void logbook_query_collect(const logbook_query_t *query, logbook_search_result_t *output,
                           logbook_page_scan_t *scan, const logbook_qso_t *qso)
{
    if (query->callsign[0] && strncasecmp(qso->call, query->callsign, strlen(query->callsign))) return;
    if (query->band[0] && strcasecmp(qso->band, query->band)) return;
    const char *mode = qso->submode[0] ? qso->submode : qso->mode;
    if (query->mode[0] && strcasecmp(mode, query->mode) && strcasecmp(qso->mode, query->mode)) return;
    if (query->since_date && qso->qso_date < query->since_date) return;
    if (query->until_date && qso->qso_date > query->until_date) return;
    if (query->us_state && logbook_us_state_index(qso) != query->us_state - 1) return;
    if (query->dxcc > 0 && qso->dxcc != query->dxcc) return;
    if (query->country[0] && strcasecmp(qso->country, query->country)) return;
    if (query->grid[0] && strcasecmp(qso->grid, query->grid)) return;
    if (query->continent[0] && strcasecmp(qso->continent, query->continent)) return;
    output->found = true; output->qso_count++;
    uint64_t stamp = stamp_of(qso);
    uint64_t first = (uint64_t)output->first_date * 1000000ULL + output->first_time;
    uint64_t latest = (uint64_t)output->latest_date * 1000000ULL + output->latest_time;
    if (!output->first_date || stamp < first) { output->first_date = qso->qso_date; output->first_time = qso->time_on; }
    if (stamp > latest) { output->latest_date = qso->qso_date; output->latest_time = qso->time_on; }
    append_unique(output->bands, sizeof(output->bands), qso->band);
    append_unique(output->modes, sizeof(output->modes), mode);
    int relation = compare(stamp, qso->unique_key, query->cursor_stamp, query->cursor_key);
    if ((query->page_direction < 0 && relation >= 0) ||
        (query->page_direction > 0 && relation <= 0)) { scan->excluded++; return; }
    scan->eligible++;
    unsigned position = 0;
    while (position < output->record_count) {
        int order = compare(stamp, qso->unique_key, stamp_of(&output->details[position]),
                            output->details[position].unique_key);
        if (query->page_direction > 0 ? order < 0 : order > 0) break;
        position++;
    }
    if (position >= LOGBOOK_SEARCH_MAX) return;
    if (output->record_count < LOGBOOK_SEARCH_MAX) output->record_count++;
    for (unsigned i = output->record_count - 1; i > position; --i) {
        output->records[i] = output->records[i - 1];
        output->details[i] = output->details[i - 1];
    }
    output->details[position] = *qso;
    logbook_qso_summary_t *row = &output->records[position];
    strlcpy(row->call, qso->call, sizeof(row->call)); strlcpy(row->band, qso->band, sizeof(row->band));
    strlcpy(row->mode, mode, sizeof(row->mode)); strlcpy(row->country, qso->country, sizeof(row->country));
    row->qso_date = qso->qso_date; row->time_on = qso->time_on;
}

void logbook_query_finish(const logbook_query_t *query, logbook_search_result_t *output,
                          const logbook_page_scan_t *scan)
{
    output->request_id = query->request_id;
    strlcpy(output->callsign, query->callsign, sizeof(output->callsign));
    if (query->page_direction > 0) {
        /* Select the nearest newer records ascending, display newest first. */
        for (unsigned i = 0; i < output->record_count / 2; ++i) {
            unsigned j = output->record_count - i - 1;
            logbook_qso_t detail = output->details[i]; output->details[i] = output->details[j]; output->details[j] = detail;
            logbook_qso_summary_t row = output->records[i]; output->records[i] = output->records[j]; output->records[j] = row;
        }
        output->has_newer = scan->eligible > LOGBOOK_SEARCH_MAX;
        output->has_older = scan->excluded > 0;
    } else {
        output->has_older = scan->eligible > LOGBOOK_SEARCH_MAX;
        output->has_newer = query->page_direction < 0 && scan->excluded > 0;
    }
}
