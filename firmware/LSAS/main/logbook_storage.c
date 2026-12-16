#include "logbook_storage.h"

#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sd_storage.h"

#define LOGBOOK_FILE_MAGIC 0x4C51534FU /* LQSO */
#define LOGBOOK_FILE_VERSION 1U
#define LOGBOOK_STATS_MAGIC 0x4C535441U /* LSTA */

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t record_size;
    uint32_t record_count;
    uint32_t reserved;
} logbook_file_header_t;

typedef struct {
    logbook_qso_t qso;
    uint32_t checksum;
} stored_qso_t;

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint32_t checksum;
    logbook_stats_t stats;
} stored_stats_t;

static const char *TAG = "logbook_store";

static uint32_t checksum(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t hash = 2166136261U;
    for (size_t i = 0; i < size; ++i) { hash ^= bytes[i]; hash *= 16777619U; }
    return hash;
}

static bool safe_name(const char *name)
{
    return name && name[0] && name[0] != '/' && !strstr(name, "..") &&
           !strchr(name, '/');
}

static void database_path(char *path, size_t size, const char *root)
{
    snprintf(path, size, "%s/logbook/qsos.bin", root);
}

static bool valid_header(const logbook_file_header_t *header)
{
    return header->magic == LOGBOOK_FILE_MAGIC && header->version == LOGBOOK_FILE_VERSION &&
           header->record_size == sizeof(stored_qso_t);
}

static esp_err_t open_database(const char *root, const char *mode, FILE **file,
                               logbook_file_header_t *header)
{
    char path[192]; database_path(path, sizeof(path), root);
    *file = fopen(path, mode);
    if (!*file && strchr(mode, '+')) {
        *file = fopen(path, "w+b");
        if (!*file) return ESP_FAIL;
        *header = (logbook_file_header_t){
            .magic = LOGBOOK_FILE_MAGIC, .version = LOGBOOK_FILE_VERSION,
            .record_size = sizeof(stored_qso_t),
        };
        if (fwrite(header, sizeof(*header), 1, *file) != 1 || fflush(*file)) {
            fclose(*file); *file = NULL; return ESP_FAIL;
        }
        return ESP_OK;
    }
    if (!*file) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    if (fread(header, sizeof(*header), 1, *file) != 1 || !valid_header(header)) {
        fclose(*file); *file = NULL; return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

static size_t next_capacity(size_t records)
{
    size_t capacity = 64;
    while (capacity < records * 2U + 1U) capacity <<= 1;
    return capacity;
}

static bool key_insert(uint64_t *table, size_t capacity, uint64_t key)
{
    if (!key) key = 1;
    size_t slot = (size_t)(key ^ (key >> 32)) & (capacity - 1);
    for (size_t probe = 0; probe < capacity; ++probe) {
        if (!table[slot]) { table[slot] = key; return true; }
        if (table[slot] == key) return false;
        slot = (slot + 1) & (capacity - 1);
    }
    return false;
}

esp_err_t logbook_storage_init(void)
{
    const char *root;
    esp_err_t result = sd_storage_acquire(5000, &root);
    if (result != ESP_OK) return result;
    logbook_file_header_t header = {0}; FILE *file = NULL;
    result = open_database(root, "r+b", &file, &header);
    if (file) fclose(file);
    sd_storage_release();
    return result;
}

esp_err_t logbook_storage_begin_write(logbook_write_session_t *session)
{
    if (!session) return ESP_ERR_INVALID_ARG;
    memset(session, 0, sizeof(*session));
    esp_err_t result = sd_storage_acquire(UINT32_MAX, &session->root);
    if (result != ESP_OK) return result;
    logbook_file_header_t header = {0};
    result = open_database(session->root, "r+b", &session->database, &header);
    if (result != ESP_OK) { sd_storage_release(); return result; }
    session->record_count = header.record_count;
    /* Reserve enough open-addressing space for a large one-shot import. The
     * table contains only 64-bit fingerprints and is released immediately. */
    session->key_capacity = next_capacity(header.record_count + 65536U);
    session->keys = heap_caps_calloc(session->key_capacity, sizeof(uint64_t),
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!session->keys) { fclose(session->database); sd_storage_release(); return ESP_ERR_NO_MEM; }
    stored_qso_t stored;
    fseek(session->database, sizeof(header), SEEK_SET);
    uint32_t valid = 0;
    while (valid < header.record_count && fread(&stored, sizeof(stored), 1, session->database) == 1) {
        if (stored.checksum != checksum(&stored.qso, sizeof(stored.qso))) break;
        key_insert(session->keys, session->key_capacity, stored.qso.unique_key);
        valid++;
    }
    session->record_count = valid; session->key_count = valid; session->active = true;
    fseek(session->database, sizeof(header) + (long)valid * sizeof(stored), SEEK_SET);
    return ESP_OK;
}

esp_err_t logbook_storage_append(logbook_write_session_t *session,
                                 logbook_qso_t *qso, bool *duplicate)
{
    if (!session || !session->active || !qso || !qso->call[0] || !qso->qso_date)
        return ESP_ERR_INVALID_ARG;
    logbook_qso_normalize(qso);
    if (!key_insert(session->keys, session->key_capacity, qso->unique_key)) {
        if (duplicate) *duplicate = true;
        return ESP_OK;
    }
    stored_qso_t stored = {.qso = *qso};
    stored.checksum = checksum(&stored.qso, sizeof(stored.qso));
    if (fwrite(&stored, sizeof(stored), 1, session->database) != 1) return ESP_FAIL;
    session->record_count++; session->key_count++;
    if (duplicate) *duplicate = false;
    return ESP_OK;
}

esp_err_t logbook_storage_open_import(logbook_write_session_t *session,
                                      const char *filename, FILE **file)
{
    if (!session || !session->active || !safe_name(filename) || !file) return ESP_ERR_INVALID_ARG;
    char path[224]; snprintf(path, sizeof(path), "%s/logbook/import/%s", session->root, filename);
    *file = fopen(path, "rb");
    return *file ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t logbook_storage_mark_imported(logbook_write_session_t *session,
                                        const char *filename)
{
    if (!session || !session->active || !safe_name(filename)) return ESP_ERR_INVALID_ARG;
    char source[224], destination[224];
    snprintf(source, sizeof(source), "%s/logbook/import/%s", session->root, filename);
    snprintf(destination, sizeof(destination), "%s/logbook/backup/%s.done", session->root, filename);
    unlink(destination);
    return rename(source, destination) == 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t logbook_storage_finish_write(logbook_write_session_t *session)
{
    if (!session || !session->active) return ESP_ERR_INVALID_STATE;
    logbook_file_header_t header = {
        .magic = LOGBOOK_FILE_MAGIC, .version = LOGBOOK_FILE_VERSION,
        .record_size = sizeof(stored_qso_t), .record_count = session->record_count,
    };
    bool okay = fflush(session->database) == 0 && fseek(session->database, 0, SEEK_SET) == 0 &&
                fwrite(&header, sizeof(header), 1, session->database) == 1 &&
                fflush(session->database) == 0;
    fclose(session->database); free(session->keys);
    memset(session, 0, sizeof(*session)); sd_storage_release();
    return okay ? ESP_OK : ESP_FAIL;
}

void logbook_storage_abort_write(logbook_write_session_t *session)
{
    if (!session || !session->active) return;
    if (session->database) fclose(session->database);
    free(session->keys); memset(session, 0, sizeof(*session)); sd_storage_release();
}

esp_err_t logbook_storage_begin_read(logbook_iterator_t *iterator)
{ return logbook_storage_begin_read_timed(iterator,UINT32_MAX); }

esp_err_t logbook_storage_begin_read_timed(logbook_iterator_t *iterator,uint32_t timeout_ms)
{
    if (!iterator) return ESP_ERR_INVALID_ARG;
    memset(iterator, 0, sizeof(*iterator)); const char *root;
    esp_err_t result = sd_storage_acquire(timeout_ms, &root);
    if (result != ESP_OK) return result;
    logbook_file_header_t header = {0};
    result = open_database(root, "rb", &iterator->database, &header);
    if (result != ESP_OK) { sd_storage_release(); return result; }
    iterator->remaining = iterator->record_count = header.record_count; iterator->active = true;
    return ESP_OK;
}

bool logbook_storage_next(logbook_iterator_t *iterator, logbook_qso_t *qso)
{
    if (!iterator || !iterator->active || !iterator->remaining || !qso) return false;
    stored_qso_t stored;
    if (fread(&stored, sizeof(stored), 1, iterator->database) != 1 ||
        stored.checksum != checksum(&stored.qso, sizeof(stored.qso))) {
        iterator->remaining = 0; iterator->failed=true; return false;
    }
    iterator->remaining--; *qso = stored.qso; return true;
}

void logbook_storage_end_read(logbook_iterator_t *iterator)
{
    if (!iterator || !iterator->active) return;
    fclose(iterator->database); memset(iterator, 0, sizeof(*iterator)); sd_storage_release();
}

bool logbook_storage_read_record(logbook_iterator_t *iterator,uint32_t record,logbook_qso_t *qso)
{
    if(!iterator||!iterator->active||record>=iterator->record_count||!qso)return false;
    uint64_t offset=sizeof(logbook_file_header_t)+(uint64_t)record*sizeof(stored_qso_t);
    if(offset>INT32_MAX||fseek(iterator->database,(long)offset,SEEK_SET)) {iterator->failed=true;return false;}
    iterator->remaining=iterator->record_count-record;
    return logbook_storage_next(iterator,qso);
}

esp_err_t logbook_storage_load_stats(logbook_stats_t *stats)
{
    if (!stats) return ESP_ERR_INVALID_ARG;
    const char *root;
    esp_err_t result = sd_storage_acquire(5000, &root); if (result != ESP_OK) return result;
    char path[192]; snprintf(path, sizeof(path), "%s/logbook/stats.dat", root);
    stored_stats_t *stored = heap_caps_malloc(sizeof(*stored), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    FILE *file = stored ? fopen(path, "rb") : NULL;
    bool okay = file && fread(stored, sizeof(*stored), 1, file) == 1 &&
        stored->magic == LOGBOOK_STATS_MAGIC && stored->size == sizeof(stored->stats) &&
        stored->stats.schema_version == LOGBOOK_STATS_SCHEMA &&
        stored->checksum == checksum(&stored->stats, sizeof(stored->stats));
    if (file) fclose(file);
    // A power loss between committing contacts and saving statistics can
    // leave a valid but older cache. Rebuild instead of restoring stale totals.
    if (okay) {
        logbook_file_header_t header = {0}; FILE *database = NULL;
        esp_err_t opened = open_database(root, "rb", &database, &header);
        okay = opened == ESP_OK && header.record_count == stored->stats.total_qsos;
        if (database) fclose(database);
    }
    if (okay) *stats = stored->stats;
    free(stored);
    sd_storage_release(); return okay ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t logbook_storage_save_stats(const logbook_stats_t *stats)
{
    if (!stats) return ESP_ERR_INVALID_ARG;
    const char *root;
    esp_err_t result = sd_storage_acquire(UINT32_MAX, &root); if (result != ESP_OK) return result;
    char path[192], temporary[200], backup[200];
    snprintf(path, sizeof(path), "%s/logbook/stats.dat", root);
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    snprintf(backup, sizeof(backup), "%s.bak", path);
    stored_stats_t *stored = heap_caps_calloc(1, sizeof(*stored), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!stored) { sd_storage_release(); return ESP_ERR_NO_MEM; }
    stored->magic = LOGBOOK_STATS_MAGIC; stored->size = sizeof(*stats); stored->stats = *stats;
    stored->checksum = checksum(&stored->stats, sizeof(stored->stats));
    FILE *file = fopen(temporary, "wb");
    bool okay = file && fwrite(stored, sizeof(*stored), 1, file) == 1 && fflush(file) == 0;
    if (file) fclose(file);
    if (okay) { unlink(backup); bool previous = rename(path, backup) == 0;
        okay = rename(temporary, path) == 0;
        if (!okay && previous) rename(backup, path); else if (previous) unlink(backup);
    }
    if (!okay) unlink(temporary);
    free(stored);
    sd_storage_release();
    if (!okay) ESP_LOGW(TAG, "Could not save statistics cache");
    return okay ? ESP_OK : ESP_FAIL;
}
