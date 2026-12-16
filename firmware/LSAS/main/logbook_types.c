#include "logbook_types.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char *const state_codes[LOGBOOK_US_STATES] = {
    "AL","AK","AZ","AR","CA","CO","CT","DE","FL","GA","HI","ID","IL","IN","IA","KS","KY","LA","ME","MD",
    "MA","MI","MN","MS","MO","MT","NE","NV","NH","NJ","NM","NY","NC","ND","OH","OK","OR","PA","RI","SC",
    "SD","TN","TX","UT","VT","VA","WA","WV","WI","WY"
};
static const char *const state_names[LOGBOOK_US_STATES] = {
    "Alabama","Alaska","Arizona","Arkansas","California","Colorado","Connecticut","Delaware","Florida","Georgia",
    "Hawaii","Idaho","Illinois","Indiana","Iowa","Kansas","Kentucky","Louisiana","Maine","Maryland","Massachusetts",
    "Michigan","Minnesota","Mississippi","Missouri","Montana","Nebraska","Nevada","New Hampshire","New Jersey","New Mexico",
    "New York","North Carolina","North Dakota","Ohio","Oklahoma","Oregon","Pennsylvania","Rhode Island","South Carolina",
    "South Dakota","Tennessee","Texas","Utah","Vermont","Virginia","Washington","West Virginia","Wisconsin","Wyoming"
};

const char *logbook_us_state_code(unsigned index) { return index < LOGBOOK_US_STATES ? state_codes[index] : "--"; }
const char *logbook_us_state_name(unsigned index) { return index < LOGBOOK_US_STATES ? state_names[index] : "Unknown"; }

int logbook_us_state_index(const logbook_qso_t *qso)
{
    if (!qso) return -1;
    /* ADIF DXCC 291 / 6 / 110 are USA / Alaska / Hawaii. Foreign STATE
     * fields are provinces or subdivisions, not Worked All States progress. */
    bool us = qso->dxcc == 291 || qso->dxcc == 6 || qso->dxcc == 110;
    if (qso->dxcc > 0 && !us) return -1;
    if (!us && strcasecmp(qso->country, "United States") &&
        strcasecmp(qso->country, "United States of America") && strcasecmp(qso->country, "USA") &&
        strcasecmp(qso->country, "US") && strcasecmp(qso->country, "Alaska") && strcasecmp(qso->country, "Hawaii")) return -1;
    char state[32]; strlcpy(state, qso->state, sizeof(state));
    char *start = state; while (isspace((unsigned char)*start)) start++;
    size_t length = strlen(start); while (length && isspace((unsigned char)start[length - 1])) start[--length] = 0;
    if (!strncasecmp(start, "US-", 3)) start += 3;
    if (!start[0]) return qso->dxcc == 6 ? 1 : qso->dxcc == 110 ? 10 : -1;
    for (unsigned i = 0; i < LOGBOOK_US_STATES; ++i)
        if (!strcasecmp(start, state_codes[i]) || !strcasecmp(start, state_names[i])) {
            if ((qso->dxcc == 6 && i != 1) || (qso->dxcc == 110 && i != 10)) return -1;
            return i;
        }
    return -1;
}

static void normalize(char *text, size_t size, bool uppercase)
{
    if (!text || !size) return;
    size_t start = 0;
    while (text[start] && isspace((unsigned char)text[start])) start++;
    if (start) memmove(text, text + start, strlen(text + start) + 1);
    size_t length = strlen(text);
    while (length && isspace((unsigned char)text[length - 1])) text[--length] = 0;
    if (uppercase)
        for (size_t i = 0; text[i]; ++i) text[i] = (char)toupper((unsigned char)text[i]);
}

static uint64_t hash_bytes(uint64_t hash, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; ++i) { hash ^= bytes[i]; hash *= 1099511628211ULL; }
    return hash;
}

const char *logbook_continent_code(logbook_continent_t value)
{
    static const char *const codes[] = {"NA", "SA", "EU", "AS", "AF", "OC", "AN"};
    return value < LOGBOOK_CONTINENT_COUNT ? codes[value] : "--";
}

const char *logbook_continent_name(logbook_continent_t value)
{
    static const char *const names[] = {"North America", "South America", "Europe",
        "Asia", "Africa", "Oceania", "Antarctica"};
    return value < LOGBOOK_CONTINENT_COUNT ? names[value] : "Unknown";
}

logbook_continent_t logbook_continent_from_code(const char *code)
{
    for (unsigned i = 0; i < LOGBOOK_CONTINENT_COUNT; ++i)
        if (code && !strcasecmp(code, logbook_continent_code(i))) return i;
    return LOGBOOK_CONT_UNKNOWN;
}

uint64_t logbook_qso_key(const logbook_qso_t *qso)
{
    uint64_t hash = 1469598103934665603ULL;
    hash = hash_bytes(hash, qso->call, strlen(qso->call));
    hash = hash_bytes(hash, &qso->qso_date, sizeof(qso->qso_date));
    hash = hash_bytes(hash, &qso->time_on, sizeof(qso->time_on));
    hash = hash_bytes(hash, qso->band, strlen(qso->band));
    if (!qso->band[0]) hash = hash_bytes(hash, qso->frequency, strlen(qso->frequency));
    hash = hash_bytes(hash, qso->mode, strlen(qso->mode));
    return hash ? hash : 1;
}

void logbook_qso_normalize(logbook_qso_t *qso)
{
    if (!qso) return;
    qso->schema_version = LOGBOOK_QSO_SCHEMA;
    normalize(qso->call, sizeof(qso->call), true);
    normalize(qso->band, sizeof(qso->band), true);
    normalize(qso->frequency, sizeof(qso->frequency), false);
    normalize(qso->mode, sizeof(qso->mode), true);
    normalize(qso->submode, sizeof(qso->submode), true);
    normalize(qso->rst_sent, sizeof(qso->rst_sent), true);
    normalize(qso->rst_received, sizeof(qso->rst_received), true);
    normalize(qso->grid, sizeof(qso->grid), true);
    normalize(qso->country, sizeof(qso->country), false);
    normalize(qso->continent, sizeof(qso->continent), true);
    normalize(qso->state, sizeof(qso->state), true);
    normalize(qso->county, sizeof(qso->county), false);
    normalize(qso->name, sizeof(qso->name), false);
    normalize(qso->qth, sizeof(qso->qth), false);
    normalize(qso->comment, sizeof(qso->comment), false);
    qso->unique_key = logbook_qso_key(qso);
}
