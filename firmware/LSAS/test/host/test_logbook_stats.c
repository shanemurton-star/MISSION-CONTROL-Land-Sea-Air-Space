#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "logbook_stats.h"
#include "logbook_storage.h"

static logbook_qso_t contacts[80];
static unsigned count, cursor;
static void add(int dxcc, const char *country, const char *state)
{
    logbook_qso_t *qso = &contacts[count++];
    qso->dxcc = dxcc;
    strlcpy(qso->country, country, sizeof(qso->country));
    strlcpy(qso->state, state, sizeof(qso->state));
    snprintf(qso->call, sizeof(qso->call), "TEST%u", count);
    strcpy(qso->grid, "FN31"); strcpy(qso->band, "20m"); strcpy(qso->mode, "FT8");
    logbook_qso_normalize(qso);
}
esp_err_t logbook_storage_begin_read(logbook_iterator_t *iterator)
{
    cursor = 0; iterator->remaining = count; return ESP_OK;
}
bool logbook_storage_next(logbook_iterator_t *iterator, logbook_qso_t *qso)
{
    if (cursor == count) return false;
    *qso = contacts[cursor++]; iterator->remaining--; return true;
}
void logbook_storage_end_read(logbook_iterator_t *iterator) { (void)iterator; }
esp_err_t logbook_storage_save_stats(const logbook_stats_t *stats)
{
    assert(stats->schema_version == LOGBOOK_STATS_SCHEMA); return ESP_OK;
}
int main(void)
{
    for (unsigned i = 0; i < LOGBOOK_US_STATES; ++i) add(291, "United States", logbook_us_state_code(i));
    add(291, "USA", " California ");
    add(291, "United States of America", "US-CA");
    add(0, "US", "New York");
    add(6, "Alaska", "");
    add(110, "Hawaii", "HI");
    add(1, "Canada", "CA"); // Foreign subdivision cannot become California.
    add(1, "Canada", "ON");
    add(202, "Puerto Rico", "PR");
    add(291, "United States", "DC"); // DC is not one of the fifty states.
    add(0, "", "CA"); // Insufficient country information: do not guess.
    add(6, "Alaska", "CA"); // Reject a contradictory entity/state pair.
    strcpy(contacts[count - 1].grid, "EN82");
    logbook_stats_t *stats = calloc(1, sizeof(*stats)); assert(stats);
    stats->generation = 7;
    assert(logbook_stats_rebuild(stats) == ESP_OK);
    assert(stats->generation == 8 && stats->unique_states == 50);
    assert(stats->total_qsos == count);
    assert(stats->state_qsos[4] == 3); // California aliases collapse to one state.
    assert(stats->state_qsos[1] == 2 && stats->state_qsos[10] == 2);
    assert(stats->state_qsos[31] == 2); // New York.
    unsigned state_contacts = 0;
    for (unsigned i = 0; i < LOGBOOK_US_STATES; ++i) state_contacts += stats->state_qsos[i];
    assert(state_contacts == 55);
    assert(stats->unique_grids == 2 && stats->grid_count == 2);
    assert(stats->grids[0].count == count - 1 && stats->grids[1].count == 1);
    free(stats);
    puts("Logbook stats tests passed: 50-state ceiling, aliases, Alaska/Hawaii, foreign/unknown/DC exclusion, QSO counts, grid counts, generation.");
}
