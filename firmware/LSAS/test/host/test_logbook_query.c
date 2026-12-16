#include "logbook_query.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static logbook_qso_t fixture[53];

static void run(const logbook_query_t *query, logbook_search_result_t *result)
{
    memset(result, 0, sizeof(*result));
    logbook_page_scan_t scan = {0};
    /* Permuted storage order must not affect ordering or page boundaries. */
    for (unsigned i = 0; i < 53; ++i) logbook_query_collect(query, result, &scan, &fixture[(i * 17) % 53]);
    logbook_query_finish(query, result, &scan);
}

static void cursor(logbook_query_t *query, const logbook_qso_t *qso, int direction)
{
    query->page_direction = direction;
    query->cursor_stamp = (uint64_t)qso->qso_date * 1000000ULL + qso->time_on;
    query->cursor_key = qso->unique_key;
}

int main(void)
{
    for (unsigned i = 0; i < 53; ++i) {
        fixture[i].unique_key = i + 1;
        fixture[i].qso_date = 20261006;
        fixture[i].time_on = 120000 + i / 20; /* Many identical timestamps. */
        strlcpy(fixture[i].call, i % 2 ? "K1TEST" : "W1TEST", sizeof(fixture[i].call));
        strlcpy(fixture[i].band, "20m", sizeof(fixture[i].band));
        strlcpy(fixture[i].mode, "MFSK", sizeof(fixture[i].mode));
        strlcpy(fixture[i].submode, "FT8", sizeof(fixture[i].submode));
        strlcpy(fixture[i].country, "United States", sizeof(fixture[i].country));
        strlcpy(fixture[i].state, "MI", sizeof(fixture[i].state));
        strlcpy(fixture[i].grid, "EN82", sizeof(fixture[i].grid));
        fixture[i].dxcc = 291;
    }
    logbook_search_result_t *result = calloc(1, sizeof(*result)); assert(result);
    logbook_query_t query = {.request_id = 99};
    run(&query, result);
    assert(result->request_id == 99 && result->qso_count == 53);
    assert(result->has_older && !result->has_newer && result->record_count == 16);
    assert(!strcmp(result->modes, "FT8"));
    unsigned remaining = 53;
    for (;;) {
        for (unsigned i = 0; i < result->record_count; ++i) assert(result->details[i].unique_key == remaining--);
        if (!result->has_older) break;
        cursor(&query, &result->details[result->record_count - 1], -1); run(&query, result);
        assert(result->has_newer && result->qso_count == 53);
    }
    assert(remaining == 0 && result->record_count == 5);
    /* Walk back from the partial last page; recover exactly the preceding pages. */
    unsigned expected_first[] = {21, 37, 53};
    for (unsigned page = 0; page < 3; ++page) {
        cursor(&query, &result->details[0], 1); run(&query, result);
        assert(result->record_count == 16);
        for (unsigned i = 0; i < 16; ++i) assert(result->details[i].unique_key == expected_first[page] - i);
        assert(result->has_newer == (page < 2));
    }
    query = (logbook_query_t){0};
    strlcpy(query.callsign, "k1", sizeof(query.callsign));
    strlcpy(query.mode, "MFSK", sizeof(query.mode));
    strlcpy(query.band, "20M", sizeof(query.band));
    strlcpy(query.grid, "en82", sizeof(query.grid));
    query.us_state = logbook_us_state_index(&fixture[0]) + 1;
    query.dxcc = 291; query.since_date = query.until_date = 20261006;
    run(&query, result); assert(result->qso_count == 26 && result->record_count == 16);
    cursor(&query, &result->details[15], -1); run(&query, result);
    assert(result->qso_count == 26 && result->record_count == 10 && !result->has_older);
    query.until_date = 20261005; run(&query, result); assert(!result->found);
    for (unsigned region = 0; region < LOGBOOK_CONTINENT_COUNT; ++region) {
        const char *code = logbook_continent_code(region);
        for (unsigned i = 0; i < 53; ++i)
            strlcpy(fixture[i].continent, i % 2 ? "" : code, sizeof(fixture[i].continent));
        query = (logbook_query_t){0}; strlcpy(query.continent, code, sizeof(query.continent));
        run(&query, result);
        assert(result->qso_count == 27 && result->record_count == 16 && result->has_older);
        for (unsigned i = 0; i < result->record_count; ++i) assert(!strcmp(result->details[i].continent, code));
        cursor(&query, &result->details[15], -1); run(&query, result);
        assert(result->qso_count == 27 && result->record_count == 11 && !result->has_older);
        cursor(&query, &result->details[0], 1); run(&query, result);
        assert(result->record_count == 16 && !result->has_newer);
        strlcpy(query.band, "6m", sizeof(query.band)); run(&query, result); assert(!result->found);
    }
    free(result);
    puts("Logbook query tests passed: paging, ties, reverse navigation, filters.");
    return 0;
}
