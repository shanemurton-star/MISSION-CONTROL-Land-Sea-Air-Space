#include "solar_observations.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
int main(int argc, char **argv) {
    assert(argc == 2);
    struct stat info;
    assert(!stat(argv[1], &info));
    FILE *f = fopen(argv[1], "rb");
    assert(f && info.st_size > 0 && info.st_size < 256 * 1024);
    char *bytes = calloc(1, info.st_size + 1);
    assert(bytes && fread(bytes, 1, info.st_size, f) == (size_t)info.st_size);
    fclose(f);
    cJSON *json = cJSON_Parse(bytes);
    assert(json);
    sh_record_t rows[128];
    unsigned n = solar_kp_records(json, info.st_mtime, rows, 128);
    assert(n && n <= 128);
    sh_archive_t *a = calloc(1, sizeof(*a));
    sh_init(a);
    unsigned kp = 0, running = 0;
    for (unsigned i = 0; i < n; i++) {
        assert(rows[i].observed_utc >= info.st_mtime - SH_RETENTION_SECONDS &&
               rows[i].retrieved_utc == info.st_mtime && rows[i].quality == SH_ESTIMATE &&
               rows[i].source == 1);
        if (rows[i].metric == 1) {
            kp++;
            assert(rows[i].interval_seconds == 10800);
        } else {
            running++;
            assert(rows[i].metric == 2 && !rows[i].interval_seconds);
        }
        assert(sh_offer(a, &rows[i], info.st_mtime));
    }
    for (unsigned i = 0; i < n; i++) {
        rows[i].retrieved_utc += 1800;
        assert(!sh_offer(a, &rows[i], info.st_mtime + 1800));
    }
    assert(a->count == n && sh_archive_valid(a));
    printf("Verified NOAA source fixture: %u actual Kp intervals + %u running-a estimates; "
           "observation/retrieval separation, seven-day trimming and repeat-fetch dedup passed. No "
           "extra feed request.\n",
           kp, running);
    free(a);
    cJSON_Delete(json);
    free(bytes);
    return 0;
}
