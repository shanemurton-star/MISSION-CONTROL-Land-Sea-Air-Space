#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "esp_err.h"
#include "logbook_types.h"

typedef struct {
    FILE *database;
    uint64_t *keys;
    size_t key_capacity;
    size_t key_count;
    uint32_t record_count;
    const char *root;
    bool active;
} logbook_write_session_t;

typedef struct {
    FILE *database;
    uint32_t remaining;
    uint32_t record_count;
    bool active;
    bool failed;
} logbook_iterator_t;

esp_err_t logbook_storage_init(void);
esp_err_t logbook_storage_begin_write(logbook_write_session_t *session);
esp_err_t logbook_storage_append(logbook_write_session_t *session,
                                 logbook_qso_t *qso, bool *duplicate);
esp_err_t logbook_storage_open_import(logbook_write_session_t *session,
                                      const char *filename, FILE **file);
esp_err_t logbook_storage_finish_write(logbook_write_session_t *session);
void logbook_storage_abort_write(logbook_write_session_t *session);
esp_err_t logbook_storage_begin_read(logbook_iterator_t *iterator);
esp_err_t logbook_storage_begin_read_timed(logbook_iterator_t *iterator,uint32_t timeout_ms);
bool logbook_storage_next(logbook_iterator_t *iterator, logbook_qso_t *qso);
/* Read an indexed ordinal within this locked, validated file generation. */
bool logbook_storage_read_record(logbook_iterator_t *iterator,uint32_t record,logbook_qso_t *qso);
void logbook_storage_end_read(logbook_iterator_t *iterator);
esp_err_t logbook_storage_load_stats(logbook_stats_t *stats);
esp_err_t logbook_storage_save_stats(const logbook_stats_t *stats);
esp_err_t logbook_storage_mark_imported(logbook_write_session_t *session,
                                        const char *filename);

