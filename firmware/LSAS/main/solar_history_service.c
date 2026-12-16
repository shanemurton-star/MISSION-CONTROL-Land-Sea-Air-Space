#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sd_asset_io.h"
#include "sd_storage.h"
#include "solar_history.h"
#include <errno.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static SemaphoreHandle_t guard;
static sh_archive_t *archive;
static sh_view_t *published;
static solar_snapshot_t pending;
static sh_record_t *pending_rows;
static unsigned pending_count;
static bool offered;
static atomic_bool running, initializing;
static atomic_uint requested_command;
static int64_t start_after_ms;
static uint32_t saved_sequence;
static const char *store_problem =
    "SD unavailable / this session only; retained values remain in RAM";

static uint32_t checksum(const void *data, size_t n) {
    const uint8_t *p = data;
    uint32_t c = 2166136261U;
    while (n--)
        c = (c ^ *p++) * 16777619U;
    return c;
}
static bool read_archive(void) {
    const char *root;
    if (sd_storage_acquire(20, &root) != ESP_OK) {
        store_problem = "SD busy or unavailable / retrying; current session retained in RAM";
        return false;
    }
    sh_archive_t *candidate =
        heap_caps_calloc(1, sizeof(*candidate), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    sh_archive_t *best = heap_caps_calloc(1, sizeof(*best), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!candidate || !best) {
        store_problem = "History memory busy / retrying; current session retained in RAM";
        free(candidate);
        free(best);
        sd_storage_release();
        return false;
    }
    sh_init(best);
    uint32_t seq = 0;
    bool found = false, unreadable = false;
    for (unsigned slot = 0; slot < 2; slot++) {
        char path[256];
        snprintf(path, sizeof(path), "%s/radio/solar-history-v1-%c.bin", root, slot ? 'b' : 'a');
        errno = 0;
        FILE *f = fopen(path, "rb");
        if (!f && errno != ENOENT)
            unreadable = true;
        if (f) {
            uint32_t h[4];
            bool ok = sd_asset_read(f, h, sizeof(h)) == sizeof(h) && h[0] == 0x53484131U &&
                      h[1] == sizeof(*candidate) &&
                      sd_asset_read(f, candidate, sizeof(*candidate)) == sizeof(*candidate) &&
                      h[2] == checksum(candidate, sizeof(*candidate)) &&
                      sh_archive_valid(candidate);
            fclose(f);
            if (!ok)
                unreadable = true;
            if (ok && h[3] >= seq) {
                *best = *candidate;
                seq = h[3];
                found = true;
            }
        }
    }
    sd_storage_release();
    free(candidate);
    if (unreadable && !found) {
        store_problem =
            "Saved Solar history could not be verified / current session retained in RAM";
        free(best);
        return false;
    }
    for (unsigned i = 0; i < archive->count; i++)
        sh_offer(best, &archive->rows[i], time(NULL));
    *archive = *best;
    saved_sequence = seq;
    free(best);
    return true;
}
static bool write_archive(void) {
    const char *root;
    if (sd_storage_acquire(20, &root) != ESP_OK) {
        store_problem = "SD history write waiting / storage busy or unavailable";
        return false;
    }
    char path[256], temporary[272];
    uint32_t sequence = saved_sequence + 1;
    snprintf(path, sizeof(path), "%s/radio/solar-history-v1-%c.bin", root,
             sequence & 1 ? 'b' : 'a');
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *f = fopen(temporary, "wb");
    bool ok = false;
    if (f) {
        uint32_t h[] = {0x53484131U, sizeof(*archive), checksum(archive, sizeof(*archive)),
                        sequence};
        ok = sd_asset_write(f, h, sizeof(h)) == sizeof(h) &&
             sd_asset_write(f, archive, sizeof(*archive)) == sizeof(*archive);
        if (ok)
            ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
        if (fclose(f))
            ok = false;
    }
    if (ok) {
        errno = 0;
        if (unlink(path) != 0 && errno != ENOENT)
            ok = false;
        if (ok && rename(temporary, path) != 0)
            ok = false;
    }
    if (!ok)
        unlink(temporary);
    sd_storage_release();
    if (ok)
        saved_sequence = sequence;
    else
        store_problem = "SD history write failed / retrying; current session retained in RAM";
    return ok;
}
static bool ingest(const solar_snapshot_t *s) {
    bool changed = false;
    int64_t now = time(NULL);
    for (unsigned i = 0; i < SH_METRICS; i++) {
        if (!(s->valid_metrics & (1U << i)))
            continue;
        const solar_metric_stamp_t *meta = &s->observations[i];
        sh_record_t r = {.observed_utc = meta->observed_utc,
                         .retrieved_utc = s->fetched_at_utc,
                         .interval_seconds = meta->interval_seconds,
                         .metric = i,
                         .source = 1,
                         .quality = meta->quality,
                         .value = NAN};
        switch (i) {
        case 0:
            r.value = s->solar_flux;
            break;
        case 1:
            r.value = s->kp_index;
            break;
        case 2:
            r.value = s->a_index;
            break;
        case 3:
            snprintf(r.category, sizeof(r.category), "%s", s->xray_class);
            break;
        case 4:
            r.value = s->solar_wind_speed;
            break;
        case 5:
            r.value = s->magnetic_field;
            break;
        case 6:
            r.value = s->radio_blackout;
            break;
        case 7:
            r.value = s->radiation_storm;
            break;
        case 8:
            r.value = s->geomagnetic_storm;
            break;
        }
        changed |= sh_offer(archive, &r, now);
    }
    return changed;
}
static void worker(void *unused) {
    (void)unused;
    sh_view_t *next = heap_caps_calloc(1, sizeof(*next), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!next) {
        running = false;
        vTaskDeleteWithCaps(NULL);
        return;
    }
    bool restored = false, dirty = false, sd_ready = false, shown_sd = false;
    uint32_t done = 0;
    unsigned last_archive = 0;
    int64_t retry = 0, queried_minute = -1;
    for (;;) {
        int64_t now_ms = esp_timer_get_time() / 1000;
        if (!restored && now_ms >= retry) {
            restored = read_archive();
            sd_ready = restored;
            retry = now_ms + 30000;
        }
        solar_snapshot_t s;
        bool have;
        sh_record_t *rows;
        unsigned count, metric, days, revision;
        xSemaphoreTake(guard, portMAX_DELAY);
        have = offered;
        if (have) {
            s = pending;
            offered = false;
        }
        rows = pending_rows;
        count = pending_count;
        pending_rows = NULL;
        pending_count = 0;
        uint32_t command = atomic_load(&requested_command);
        metric = command & 15;
        days = (command >> 4) & 15;
        if (days != 1)
            days = 7;
        revision = command;
        xSemaphoreGive(guard);
        if (rows) {
            for (unsigned i = 0; i < count; i++)
                dirty |= sh_offer(archive, &rows[i], time(NULL));
            free(rows);
        }
        if (have)
            dirty |= ingest(&s);
        uint32_t prior = archive->revision;
        sh_prune(archive, time(NULL));
        dirty |= prior != archive->revision;
        if (dirty && restored && now_ms >= retry) {
            sd_ready = write_archive();
            if (sd_ready)
                dirty = false;
            retry = now_ms + 30000;
        }
        if (revision != done || last_archive != archive->revision || !published->revision ||
            shown_sd != sd_ready || queried_minute != time(NULL) / 60) {
            sh_query(archive, metric, days, time(NULL), next);
            next->sd_available = sd_ready;
            next->failed = !sd_ready;
            next->revision = published->revision + 1;
            if (!sd_ready)
                snprintf(next->message, sizeof(next->message), "%s", store_problem);
            xSemaphoreTake(guard, portMAX_DELAY);
            *published = *next;
            xSemaphoreGive(guard);
            done = revision;
            last_archive = archive->revision;
            shown_sd = sd_ready;
            queried_minute = time(NULL) / 60;
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}
void solar_history_init(void) {
    if (running)
        return;
    bool expected = false;
    if (!atomic_compare_exchange_strong(&initializing, &expected, true))
        return;
    int64_t now = esp_timer_get_time() / 1000;
    if (now < start_after_ms) {
        initializing = false;
        return;
    }
    start_after_ms = now + 2000;
    if (!guard)
        guard = xSemaphoreCreateMutex();
    if (guard) {
        if (!archive)
            archive = heap_caps_calloc(1, sizeof(*archive), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!published)
            published =
                heap_caps_calloc(1, sizeof(*published), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (archive && published) {
            if (!archive->magic)
                sh_init(archive);
            running = true;
            if (xTaskCreateWithCaps(worker, "solar_history", 8192, NULL, 1, NULL,
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
                running = false;
        }
    }
    initializing = false;
}
void solar_history_offer(const solar_snapshot_t *s) {
    if (!s)
        return;
    solar_history_init();
    if (!guard)
        return;
    xSemaphoreTake(guard, portMAX_DELAY);
    pending = *s;
    offered = true;
    xSemaphoreGive(guard);
}
void solar_history_offer_observations(sh_record_t *rows, unsigned count) {
    if (!rows)
        return;
    if (!count || count > 128) {
        free(rows);
        return;
    }
    solar_history_init();
    if (!guard) {
        free(rows);
        return;
    }
    xSemaphoreTake(guard, portMAX_DELAY);
    free(pending_rows);
    pending_rows = rows;
    pending_count = count;
    xSemaphoreGive(guard);
}
void solar_history_request(unsigned m, unsigned days) {
    if (m >= SH_METRICS)
        return;
    unsigned previous = atomic_load(&requested_command), next;
    do {
        next = ((previous + 0x100U) & 0xffffff00U) | ((days == 1 ? 1U : 7U) << 4) | m;
    } while (!atomic_compare_exchange_weak(&requested_command, &previous, next));
    solar_history_init();
}
bool solar_history_copy(sh_view_t *v) {
    if (!v)
        return false;
    if (!running) {
        solar_history_init();
        if (!running) {
            memset(v, 0, sizeof(*v));
            unsigned c = atomic_load(&requested_command);
            v->metric = c & 15;
            v->days = ((c >> 4) & 15) == 1 ? 1 : 7;
            v->revision = UINT32_MAX;
            v->failed = true;
            v->latest = v->low = v->high = NAN;
            v->now = time(NULL);
            v->clock_valid = v->now >= 1704067200;
            snprintf(v->message, sizeof(v->message),
                     "History worker unavailable / retrying; current readings remain available");
            return true;
        }
    }
    if (!guard || !published || xSemaphoreTake(guard, 0) != pdTRUE)
        return false;
    *v = *published;
    xSemaphoreGive(guard);
    return true;
}
