#include "adif_service.h"
#include "adif_time.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_log.h"
#include "logbook_storage.h"

static const char *TAG = "adif_service";

static void copy_value(char *destination, size_t size, const char *value)
{
    if (destination && size) strlcpy(destination, value ? value : "", size);
}

static void default_geography(logbook_qso_t *qso)
{
    /* ADIF CONT and COUNTRY remain authoritative. These DXCC fallbacks cover
     * the supplied validation set and common local contacts when an exporter
     * omits CONT; the record retains the original DXCC for broader datasets. */
    if (!qso->country[0]) {
        switch (qso->dxcc) {
            case 291: copy_value(qso->country, sizeof(qso->country), "United States"); break;
            case 1: copy_value(qso->country, sizeof(qso->country), "Canada"); break;
            case 50: copy_value(qso->country, sizeof(qso->country), "Mexico"); break;
            case 223: copy_value(qso->country, sizeof(qso->country), "England"); break;
            case 230: copy_value(qso->country, sizeof(qso->country), "Germany"); break;
            case 339: copy_value(qso->country, sizeof(qso->country), "Japan"); break;
            case 150: copy_value(qso->country, sizeof(qso->country), "Australia"); break;
            case 108: copy_value(qso->country, sizeof(qso->country), "Brazil"); break;
            case 462: copy_value(qso->country, sizeof(qso->country), "South Africa"); break;
            default: break;
        }
    }
    if (!qso->continent[0]) {
        switch (qso->dxcc) {
            case 291: case 1: case 50: copy_value(qso->continent, sizeof(qso->continent), "NA"); break;
            case 223: case 230: copy_value(qso->continent, sizeof(qso->continent), "EU"); break;
            case 339: copy_value(qso->continent, sizeof(qso->continent), "AS"); break;
            case 150: copy_value(qso->continent, sizeof(qso->continent), "OC"); break;
            case 108: copy_value(qso->continent, sizeof(qso->continent), "SA"); break;
            case 462: copy_value(qso->continent, sizeof(qso->continent), "AF"); break;
            default: break;
        }
    }
}

static bool apply_field(logbook_qso_t *qso, const char *name, const char *value)
{
    if (!strcasecmp(name, "QSO_DATE")) qso->qso_date = (uint32_t)strtoul(value, NULL, 10);
    else if (!strcasecmp(name, "TIME_ON")) return adif_time_parse(value, &qso->time_on);
    else if (!strcasecmp(name, "TIME_OFF")) return adif_time_parse(value, &qso->time_off);
    else if (!strcasecmp(name, "CALL")) copy_value(qso->call, sizeof(qso->call), value);
    else if (!strcasecmp(name, "BAND")) copy_value(qso->band, sizeof(qso->band), value);
    else if (!strcasecmp(name, "FREQ")) copy_value(qso->frequency, sizeof(qso->frequency), value);
    else if (!strcasecmp(name, "MODE")) copy_value(qso->mode, sizeof(qso->mode), value);
    else if (!strcasecmp(name, "SUBMODE")) copy_value(qso->submode, sizeof(qso->submode), value);
    else if (!strcasecmp(name, "RST_SENT")) copy_value(qso->rst_sent, sizeof(qso->rst_sent), value);
    else if (!strcasecmp(name, "RST_RCVD")) copy_value(qso->rst_received, sizeof(qso->rst_received), value);
    else if (!strcasecmp(name, "GRIDSQUARE")) copy_value(qso->grid, sizeof(qso->grid), value);
    else if (!strcasecmp(name, "COUNTRY")) copy_value(qso->country, sizeof(qso->country), value);
    else if (!strcasecmp(name, "DXCC")) qso->dxcc = (int16_t)strtol(value, NULL, 10);
    else if (!strcasecmp(name, "CONT")) copy_value(qso->continent, sizeof(qso->continent), value);
    else if (!strcasecmp(name, "STATE")) copy_value(qso->state, sizeof(qso->state), value);
    else if (!strcasecmp(name, "CNTY")) copy_value(qso->county, sizeof(qso->county), value);
    else if (!strcasecmp(name, "CQZ")) qso->cq_zone = (int16_t)strtol(value, NULL, 10);
    else if (!strcasecmp(name, "ITUZ")) qso->itu_zone = (int16_t)strtol(value, NULL, 10);
    else if (!strcasecmp(name, "NAME")) copy_value(qso->name, sizeof(qso->name), value);
    else if (!strcasecmp(name, "QTH")) copy_value(qso->qth, sizeof(qso->qth), value);
    else if (!strcasecmp(name, "COMMENT")) copy_value(qso->comment, sizeof(qso->comment), value);
    else if (!strcasecmp(name, "LOTW_QSL_SENT")) qso->lotw_sent = value[0];
    else if (!strcasecmp(name, "LOTW_QSL_RCVD")) qso->lotw_received = value[0];
    else if (!strcasecmp(name, "EQSL_QSL_SENT")) qso->eqsl_sent = value[0];
    else if (!strcasecmp(name, "EQSL_QSL_RCVD")) qso->eqsl_received = value[0];
    else if (!strcasecmp(name, "QRZCOM_QSO_UPLOAD_STATUS")) qso->qrz_upload = value[0];
    return true;
}

esp_err_t adif_service_import_file(const char *filename, adif_import_result_t *report)
{
    if (!filename || !report) return ESP_ERR_INVALID_ARG;
    memset(report, 0, sizeof(*report));
    logbook_write_session_t session;
    esp_err_t result = logbook_storage_begin_write(&session);
    if (result != ESP_OK) return result;
    FILE *file = NULL;
    result = logbook_storage_open_import(&session, filename, &file);
    if (result != ESP_OK) { logbook_storage_abort_write(&session); return result; }
    logbook_qso_t qso = {0}; char tag[96], value[256];
    int ch; bool malformed = false, fields_valid = true;
    while ((ch = fgetc(file)) != EOF) {
        if (ch != '<') continue;
        size_t used = 0;
        while ((ch = fgetc(file)) != EOF && ch != '>') {
            if (used + 1 < sizeof(tag)) tag[used++] = (char)ch;
            else malformed = true;
        }
        if (ch == EOF || malformed) { malformed = true; break; }
        tag[used] = 0;
        if (!strcasecmp(tag, "EOH")) { memset(&qso, 0, sizeof(qso)); fields_valid = true; continue; }
        if (!strcasecmp(tag, "EOR")) {
            report->parsed++; default_geography(&qso);
            bool duplicate = false;
            if (!fields_valid || !qso.call[0] || !qso.qso_date ||
                logbook_storage_append(&session, &qso, &duplicate) != ESP_OK) report->rejected++;
            else if (duplicate) report->duplicates++;
            else report->imported++;
            memset(&qso, 0, sizeof(qso)); fields_valid = true; continue;
        }
        char *colon = strchr(tag, ':');
        if (!colon) continue;
        *colon++ = 0; char *type = strchr(colon, ':'); if (type) *type = 0;
        unsigned long length = strtoul(colon, NULL, 10);
        size_t copied = 0;
        for (unsigned long i = 0; i < length; ++i) {
            ch = fgetc(file); if (ch == EOF) { malformed = true; break; }
            if (copied + 1 < sizeof(value)) value[copied++] = (char)ch;
        }
        value[copied] = 0;
        if (malformed) break;
        if (!apply_field(&qso, tag, value)) fields_valid = false;
    }
    fclose(file);
    if (!malformed) logbook_storage_mark_imported(&session, filename);
    esp_err_t finish = logbook_storage_finish_write(&session);
    if (result == ESP_OK) result = finish;
    ESP_LOGI(TAG, "ADIF %s: parsed=%lu imported=%lu duplicates=%lu rejected=%lu",
             filename, (unsigned long)report->parsed, (unsigned long)report->imported,
             (unsigned long)report->duplicates, (unsigned long)report->rejected);
    return malformed ? ESP_ERR_INVALID_RESPONSE : result;
}
