#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOGBOOK_QSO_SCHEMA 1U
#define LOGBOOK_CONTINENT_COUNT 7U
#define LOGBOOK_ENTITY_MAX 352U
#define LOGBOOK_BAND_BUCKETS 16U
#define LOGBOOK_MODE_BUCKETS 16U
#define LOGBOOK_RECENT_MAX 8U
#define LOGBOOK_SEARCH_MAX 16U
#define LOGBOOK_STATS_SCHEMA 2U
#define LOGBOOK_US_STATES 50U
#define LOGBOOK_GRID_BUCKETS 256U

typedef enum {
    LOGBOOK_CONT_NA, LOGBOOK_CONT_SA, LOGBOOK_CONT_EU,
    LOGBOOK_CONT_AS, LOGBOOK_CONT_AF, LOGBOOK_CONT_OC,
    LOGBOOK_CONT_AN, LOGBOOK_CONT_UNKNOWN = 255,
} logbook_continent_t;

typedef struct {
    uint32_t schema_version;
    uint64_t unique_key;
    uint32_t qso_date;       /* YYYYMMDD */
    uint32_t time_on;        /* HHMMSS */
    uint32_t time_off;
    int16_t dxcc;
    int16_t cq_zone;
    int16_t itu_zone;
    char call[20];
    char band[10];
    char frequency[16];
    char mode[16];
    char submode[16];
    char rst_sent[8];
    char rst_received[8];
    char grid[9];
    char country[48];
    char continent[3];
    char state[16];
    char county[36];
    char name[40];
    char qth[48];
    char comment[96];
    char lotw_sent;
    char lotw_received;
    char eqsl_sent;
    char eqsl_received;
    char qrz_upload;
} logbook_qso_t;

typedef struct {
    int16_t dxcc;
    uint32_t count;
    char continent[3];
    char country[48];
} logbook_entity_stat_t;

typedef struct {
    char name[16];
    uint32_t count;
} logbook_bucket_stat_t;

typedef struct {
    char call[20];
    char band[10];
    char mode[16];
    char country[48];
    uint32_t qso_date;
    uint32_t time_on;
} logbook_qso_summary_t;

typedef struct {
    uint32_t schema_version;
    uint32_t generation;
    int64_t generated_at_utc;
    uint32_t total_qsos;
    uint32_t qsos_today;
    uint32_t unique_callsigns;
    uint32_t unique_dxcc;
    uint32_t unique_states;
    uint32_t unique_grids;
    uint32_t state_qsos[LOGBOOK_US_STATES];
    uint16_t grid_count;
    logbook_bucket_stat_t grids[LOGBOOK_GRID_BUCKETS];
    uint32_t continent_counts[LOGBOOK_CONTINENT_COUNT];
    uint16_t entity_count;
    uint8_t band_count;
    uint8_t mode_count;
    uint8_t recent_count;
    logbook_entity_stat_t entities[LOGBOOK_ENTITY_MAX];
    logbook_bucket_stat_t bands[LOGBOOK_BAND_BUCKETS];
    logbook_bucket_stat_t modes[LOGBOOK_MODE_BUCKETS];
    logbook_qso_summary_t recent[LOGBOOK_RECENT_MAX];
} logbook_stats_t;

typedef struct {
    char callsign[20]; /* Empty searches all contacts; otherwise prefix match. */
    char band[10];
    char mode[16];
    uint32_t since_date;
    uint32_t until_date;
    uint8_t us_state; /* 1-based state index; zero means no state filter. */
    int16_t dxcc;
    char country[48];
    char grid[9];
    uint64_t cursor_stamp;
    char continent[3]; /* Empty means all regions. */
    uint64_t cursor_key;
    int8_t page_direction; /* -1 older, +1 newer, zero latest. */
    uint32_t request_id;
} logbook_query_t;

typedef struct {
    uint32_t revision;
    uint32_t request_id;
    bool loading;
    bool found;
    char callsign[20];
    uint32_t qso_count;
    uint32_t first_date;
    uint32_t first_time;
    uint32_t latest_date;
    uint32_t latest_time;
    char bands[96];
    char modes[96];
    uint8_t record_count;
    logbook_qso_summary_t records[LOGBOOK_SEARCH_MAX];
    logbook_qso_t details[LOGBOOK_SEARCH_MAX];
    bool failed;
    bool has_older;
    bool has_newer;
} logbook_search_result_t;

const char *logbook_continent_code(logbook_continent_t continent);
const char *logbook_continent_name(logbook_continent_t continent);
logbook_continent_t logbook_continent_from_code(const char *code);
uint64_t logbook_qso_key(const logbook_qso_t *qso);
void logbook_qso_normalize(logbook_qso_t *qso);
int logbook_us_state_index(const logbook_qso_t *qso);
const char *logbook_us_state_code(unsigned index);
const char *logbook_us_state_name(unsigned index);
