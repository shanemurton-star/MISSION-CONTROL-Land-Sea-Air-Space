#include "hf_noise_data.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool line_read(FILE *file, char line[256])
{
    return fgets(line, 256, file) && !ferror(file) &&
           (strchr(line, '\n') || feof(file));
}

static char *trim(char *line)
{
    while (isspace((unsigned char)*line)) ++line;
    size_t length = strlen(line);
    while (length && isspace((unsigned char)line[length - 1])) line[--length] = '\0';
    return line;
}

static bool section_read(FILE *file, const char *header, double *values, unsigned count,
                         bool (*checkpoint)(void *),void *context)
{
    char line[256];
    if (!line_read(file, line) || strcmp(trim(line), header)) return false;
    for (unsigned offset = 0; offset < count;) {
        if(checkpoint && !checkpoint(context)) return false;
        if (!line_read(file, line)) return false;
        char *cursor = line;
        unsigned entries = count - offset < 5 ? count - offset : 5;
        for (unsigned i = 0; i < entries; ++i) {
            if (i && !isspace((unsigned char)*cursor)) return false;
            char *end;
            errno = 0;
            double number = strtod(cursor, &end);
            if (end == cursor || errno == ERANGE || !isfinite(number)) return false;
            values[offset++] = number;
            cursor = end;
        }
        while (isspace((unsigned char)*cursor)) ++cursor;
        if (*cursor) return false;
    }
    return true;
}

bool hf_noise_data_load(hf_noise_data_t *data, FILE *file, unsigned month)
{ return hf_noise_data_load_checked(data,file,month,NULL,NULL); }

bool hf_noise_data_load_checked(hf_noise_data_t *data, FILE *file, unsigned month,
                               bool (*checkpoint)(void *),void *context)
{
    if (!data) return false;
    data->valid = false;
    data->month = 0;
    if (!file || month < 1 || month > 12 || fseek(file, 0, SEEK_SET)) return false;
    char line[256];
    if (!line_read(file, line)) return false;
    char *header = trim(line), *end;
    if (strncmp(header, "month = ", 8)) return false;
    errno = 0;
    unsigned long found_month = strtoul(header + 8, &end, 10);
    if (end == header + 8 || errno == ERANGE || found_month != month ||
        !isspace((unsigned char)*end) || strcmp(trim(end), "ITU Ionospheric coefficients")) return false;
    /* The official format has 1563 pre-noise lines. Skip boundedly, checking
     * every read and rejecting an unexpected first noise-section position. */
    for (unsigned i = 0; i < 1563; ++i) {
        if(checkpoint && !checkpoint(context)) return false;
        if (!line_read(file, line)) return false;
    }
    if (!section_read(file, "fakp(29,16,6)", data->fakp, 6 * 16 * 29,checkpoint,context) ||
        !section_read(file, "fakabp(2,6)", data->fakabp, 6 * 2,checkpoint,context) ||
        !section_read(file, "dud(5,12,5)", data->dud, 5 * 12 * 5,checkpoint,context) ||
        !section_read(file, "fam(14,12)", data->fam, 12 * 14,checkpoint,context)) return false;
    data->month = month;
    data->valid = true;
    return true;
}
