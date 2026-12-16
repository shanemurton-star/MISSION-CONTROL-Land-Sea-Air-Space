#include "adif_service.h"
#include "adif_time.h"
#include "logbook_storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Run the production streaming importer without accessing an SD or QRZ. */
static FILE *input;
static uint64_t keys[100000];
static unsigned count, n7jfb;
static bool export_check;

esp_err_t logbook_storage_begin_write(logbook_write_session_t *s)
{ memset(s, 0, sizeof(*s)); s->active = true; count = n7jfb = 0; return ESP_OK; }
esp_err_t logbook_storage_open_import(logbook_write_session_t *s, const char *name, FILE **f)
{ (void)s; (void)name; *f = input; return ESP_OK; }
esp_err_t logbook_storage_append(logbook_write_session_t *s, logbook_qso_t *q, bool *duplicate)
{
    (void)s;
    logbook_qso_normalize(q);
    for (unsigned i = 0; i < count; ++i) if (keys[i] == q->unique_key) {
        *duplicate = true; return ESP_OK;
    }
    assert(count < sizeof(keys) / sizeof(keys[0]));
    keys[count++] = q->unique_key; *duplicate = false;
    assert(q->time_on / 10000U < 24 && (q->time_on / 100U) % 100U < 60 && q->time_on % 100U < 60);
    if (export_check) assert(q->time_on % 100U == 0 && q->time_off % 100U == 0);
    if (!strcmp(q->call, "N7JFB")) {
        assert(q->qso_date == 20261015 && q->time_on == 13700 && q->time_off == 13800);
        n7jfb++;
    }
    return ESP_OK;
}
esp_err_t logbook_storage_mark_imported(logbook_write_session_t *s, const char *name)
{ (void)s; (void)name; return ESP_OK; }
esp_err_t logbook_storage_finish_write(logbook_write_session_t *s)
{ s->active = false; return ESP_OK; }
void logbook_storage_abort_write(logbook_write_session_t *s) { s->active = false; }

static void check_time(const char *text, uint32_t expected)
{ uint32_t actual = 999999; assert(adif_time_parse(text, &actual)); assert(actual == expected); }

int main(int argc, char **argv)
{
    check_time("0137", 13700); check_time("013700", 13700);
    check_time("0000", 0); check_time("000000", 0);
    check_time("000137", 137); check_time("2359", 235900); check_time("235959", 235959);
    const char *invalid[] = {"", "137", "01370", "0137000", "2400", "1260", "235960", "-137", "01:37", "01x7"};
    for (unsigned i = 0; i < sizeof(invalid)/sizeof(invalid[0]); ++i) {
        uint32_t value = 123; assert(!adif_time_parse(invalid[i], &value)); assert(value == 123);
    }
    assert(!adif_time_parse(NULL, NULL));
    input = tmpfile(); assert(input);
    fputs("<EOH><CALL:5>N7JFB<QSO_DATE:8>20261015<TIME_ON:4>0137<TIME_OFF:4>0138<EOR>"
          "<CALL:5>N7JFB<QSO_DATE:8>20261015<TIME_ON:6>013700<TIME_OFF:6>013800<EOR>"
          "<CALL:5>K1BAD<QSO_DATE:8>20261015<TIME_ON:4>2400<EOR>"
          "<CALL:5>K2BAD<QSO_DATE:8>20261015<TIME_OFF:4>1260<EOR>"
          "<CALL:5>K3BAD<QSO_DATE:8>20261015<TIME_ON:4>12x0<TIME_ON:4>1200<EOR>"
          "<CALL:6>K1GOOD<QSO_DATE:8>20261015<TIME_ON:6>000137<EOR>", input);
    rewind(input);
    adif_import_result_t report;
    assert(adif_service_import_file("fixture.adi", &report) == ESP_OK);
    assert(report.parsed == 6 && report.imported == 2 && report.duplicates == 1 && report.rejected == 3);
    assert(n7jfb == 1);
    if (argc == 2) {
        input = fopen(argv[1], "rb"); assert(input); export_check = true;
        assert(adif_service_import_file("private-export.adi", &report) == ESP_OK);
        assert(report.parsed == 7311 && report.rejected == 0 && n7jfb == 1);
        printf("Full export: %u valid records, %u unique, N7JFB 01:37-01:38 UTC verified\n",
               report.parsed, report.imported);
    }
    puts("ADIF time/import tests passed");
}
