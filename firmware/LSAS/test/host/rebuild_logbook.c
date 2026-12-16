/* Offline, private SD recovery tool. Uses the firmware's importer, storage,
 * key generation and record checksums, not a second ADIF implementation.
 * Work only in a new staging directory, then verify before deploying. */
#include "adif_service.h"
#include "logbook_storage.h"
#include "sd_storage.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

_Static_assert(sizeof(logbook_qso_t) == 432, "ESP32-P4 QSO layout required");
_Static_assert(offsetof(logbook_qso_t, call) == 34, "ESP32-P4 call offset required");
static const char *staging_root;
esp_err_t sd_storage_acquire(uint32_t timeout, const char **root)
{ (void)timeout; *root = staging_root; return ESP_OK; }
void sd_storage_release(void) {}

static void inspect(void)
{
    logbook_iterator_t iterator;
    assert(logbook_storage_begin_read(&iterator) == ESP_OK);
    unsigned count = 0, n7jfb = 0;
    logbook_qso_t q;
    while (logbook_storage_next(&iterator, &q)) {
        count++;
        if (!strcmp(q.call, "N7JFB")) {
            printf("N7JFB date=%u raw_time_on=%u raw_time_off=%u display=%02u:%02u UTC key=%llu\n",
                   q.qso_date, q.time_on, q.time_off, q.time_on / 10000U,
                   (q.time_on / 100U) % 100U, (unsigned long long)q.unique_key);
            n7jfb++;
        }
    }
    assert(!iterator.failed);
    logbook_storage_end_read(&iterator);
    printf("Verified %u stored-record checksums; %u N7JFB records\n", count, n7jfb);
}

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) {
        fprintf(stderr, "Usage: %s --inspect ROOT | --rebuild NEW_ROOT ADIF\n", argv[0]);
        return 2;
    }
    staging_root = argv[2];
    if (!strcmp(argv[1], "--inspect") && argc == 3) { inspect(); return 0; }
    if (strcmp(argv[1], "--rebuild") || argc != 4) return 2;
    char path[512];
    snprintf(path, sizeof(path), "%s/logbook", staging_root); assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/logbook/import", staging_root); assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/logbook/backup", staging_root); assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/logbook/import/import.adi", staging_root);
    FILE *source = fopen(argv[3], "rb"), *out = fopen(path, "wbx"); assert(source && out);
    unsigned char buffer[16384]; size_t size;
    while ((size = fread(buffer, 1, sizeof(buffer), source))) assert(fwrite(buffer, 1, size, out) == size);
    assert(!ferror(source)); assert(fclose(source) == 0); assert(fclose(out) == 0);
    adif_import_result_t report;
    assert(adif_service_import_file("import.adi", &report) == ESP_OK);
    assert(report.parsed == 7311 && report.imported == 7311 && !report.duplicates && !report.rejected);
    inspect();
    /* Import the identical export again: corrected timestamps must deduplicate. */
    snprintf(path, sizeof(path), "%s/logbook/backup/import.adi.done", staging_root);
    char import[512]; snprintf(import, sizeof(import), "%s/logbook/import/import.adi", staging_root);
    assert(rename(path, import) == 0);
    assert(adif_service_import_file("import.adi", &report) == ESP_OK);
    assert(report.duplicates == 7311 && !report.imported && !report.rejected);
    inspect();
    puts("Staged database rebuild and repeat-import checks passed");
}
