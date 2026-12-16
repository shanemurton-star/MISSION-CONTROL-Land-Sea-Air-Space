#define ESP_PLATFORM 1
void vTaskDeleteWithCaps(void *);
#include "../../main/solar_history_service.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
size_t art_test_dma_free = 32 * 1024;
unsigned art_test_pixel_failures;
static char *card_root;
static bool unavailable;
void art_test_log(const char *a, const char *b, ...) {
    (void)a;
    (void)b;
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) {
    static int m;
    return &m;
}
int xSemaphoreTake(SemaphoreHandle_t m, TickType_t t) {
    (void)m;
    (void)t;
    return 1;
}
void xSemaphoreGive(SemaphoreHandle_t m) { (void)m; }
int xTaskCreateWithCaps(void (*fn)(void *), const char *n, unsigned s, void *a, unsigned p, void *h,
                        unsigned c) {
    (void)fn;
    (void)n;
    (void)s;
    (void)a;
    (void)p;
    (void)h;
    (void)c;
    return 0;
}
void vTaskDeleteWithCaps(void *p) { (void)p; }
void vTaskDelay(unsigned n) { (void)n; }
int64_t esp_timer_get_time(void) { return 0; }
esp_err_t sd_storage_acquire(uint32_t wait, const char **root) {
    assert(wait == 20);
    if (unavailable)
        return ESP_ERR_TIMEOUT;
    *root = card_root;
    return ESP_OK;
}
void sd_storage_release(void) {}
int main(void) {
    char path[] = "/tmp/mc-solar-history-XXXXXX";
    card_root = mkdtemp(path);
    assert(card_root);
    char radio[512], a[512], b[512];
    snprintf(radio, sizeof(radio), "%s/radio", card_root);
    assert(!mkdir(radio, 0700));
    snprintf(a, sizeof(a), "%s/solar-history-v1-a.bin", radio);
    snprintf(b, sizeof(b), "%s/solar-history-v1-b.bin", radio);
    archive = calloc(1, sizeof(*archive));
    assert(archive);
    sh_init(archive);
    int64_t now = time(NULL);
    sh_record_t r = {.observed_utc = now - 10800,
                     .retrieved_utc = now,
                     .interval_seconds = 10800,
                     .metric = 1,
                     .quality = SH_ESTIMATE,
                     .source = 1,
                     .value = 3};
    assert(sh_offer(archive, &r, now) && write_archive() && saved_sequence == 1);
    r.value = 4;
    assert(sh_offer(archive, &r, now) && write_archive() && saved_sequence == 2);
    sh_init(archive);
    assert(read_archive() && archive->count == 1 && archive->rows[0].value == 4 &&
           saved_sequence == 2);
    FILE *f = fopen(a, "wb");
    assert(f);
    fputs("interrupted", f);
    fclose(f);
    sh_init(archive);
    assert(read_archive() && archive->count == 1 && archive->rows[0].value == 3 &&
           saved_sequence == 1);
    f = fopen(b, "r+b");
    assert(f);
    assert(!fseek(f, 100, SEEK_SET));
    int value = fgetc(f);
    assert(!fseek(f, 100, SEEK_SET));
    fputc(value ^ 1, f);
    fclose(f);
    unsigned count = archive->count;
    assert(!read_archive() && archive->count == count);
    unavailable = true;
    assert(!read_archive() && archive->count == count);
    unavailable = false;
    assert(!unlink(a) && !unlink(b));
    assert(read_archive() &&
           archive->count == 1); /* merge this-session values after reconnection */
    art_test_dma_free = 16 * 1024;
    assert(!write_archive());
    art_test_dma_free = 32 * 1024;
    assert(write_archive());
    sh_init(archive);
    assert(read_archive() && archive->count == 1);
    archive->rows[0].metric = 255;
    assert(!sh_archive_valid(archive));
    archive->rows[0].metric = 1;
    memset(archive->rows[0].category, 'X', sizeof(archive->rows[0].category));
    assert(!sh_archive_valid(archive));
    sh_init(archive);
    solar_history_request(5, 1);
    sh_view_t *v = calloc(1, sizeof(*v));
    assert(solar_history_copy(v) && v->metric == 5 && v->days == 1 && v->failed && !v->loading);
    initializing = true;
    solar_history_request(1, 7);
    initializing = false;
    assert(solar_history_copy(v) && v->metric == 1 && v->days == 7);
    free(v);
    free(published);
    free(archive);
    unlink(a);
    unlink(b);
    rmdir(radio);
    rmdir(card_root);
    puts("Solar storage PASS: real A/B files, newest commit, interrupted-write fallback, payload "
         "checksum, both-invalid protection, bounded SD lease, DMA failure, reconnection merge and "
         "structural validation. Host filesystem, not physical SD.");
    return 0;
}
