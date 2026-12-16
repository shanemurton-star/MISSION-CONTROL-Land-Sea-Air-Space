#include "hf_variability.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static unsigned index_of(unsigned season, unsigned hour, unsigned latitude,
                         unsigned ssn_range, unsigned decile)
{
    return ((((season * 24U + hour) * 19U + latitude) * 3U + ssn_range) * 2U + decile);
}

static bool read_line(FILE *file, char line[256])
{
    return fgets(line, 256, file) && !ferror(file) && (strchr(line, '\n') || feof(file));
}

static char *trim(char *line)
{
    while (isspace((unsigned char)*line)) ++line;
    size_t length = strlen(line);
    while (length && isspace((unsigned char)line[length - 1])) line[--length] = 0;
    return line;
}

bool hf_variability_load(hf_variability_t *data, FILE *file)
{ return hf_variability_load_checked(data,file,NULL,NULL); }

bool hf_variability_load_checked(hf_variability_t *data, FILE *file,
                                 bool (*checkpoint)(void *),void *context)
{
    if (!data) return false;
    data->valid = false;
    if (!file || fseek(file, 0, SEEK_SET)) return false;
    char line[256];
    if (!read_line(file, line)) return false;
    char *title = trim(line);
    if (!strncmp(title, "\xEF\xBB\xBF", 3)) title += 3;
    /* The pinned file is named -3 but identifies itself as P.1239-2. */
    if (strcmp(title, "ITU-R P.1239-2") || !read_line(file, line) ||
        strcmp(trim(line), "TABLE 2 and TABLE 3")) return false;
    const char *seasons[] = {"winter", "equinox", "summer"};
    const char *ranges[] = {"R12 < 50", "50 <= R12 <= 100", "R12 > 100"};
    for (unsigned decile = 0; decile < 2; ++decile)
        for (unsigned season = 0; season < 3; ++season)
            for (unsigned range = 0; range < 3; ++range) {
                if (!read_line(file, line)) return false;
                const char *separator = !decile && !season && !range ?
                    "Lower and Upper decile factors for within-the-month variations of foF2" : "";
                if (strcmp(trim(line), separator)) return false;
                char expected[128];
                snprintf(expected, sizeof(expected), "%c) foF2 variability: %s decile, %s, %s",
                    'a' + season * 3 + range, decile ? "upper" : "lower", seasons[season], ranges[range]);
                if (!read_line(file, line) || strcmp(trim(line), expected) ||
                    !read_line(file, line) || strncmp(trim(line), "Lat.", 4) ||
                    !read_line(file, line)) return false;
                /* Require all 24 labelled columns in the correct order. */
                char *cursor = line;
                for (unsigned hour = 0; hour < 24; ++hour) {
                    if (hour && !isspace((unsigned char)*cursor)) return false;
                    char *end; errno = 0;
                    unsigned long column = strtoul(cursor, &end, 10);
                    if (end == cursor || errno == ERANGE || column != hour) return false;
                    cursor = end;
                }
                if (*trim(cursor)) return false;
                for (int latitude = 18; latitude >= 0; --latitude) {
                    if(checkpoint && !checkpoint(context)) return false;
                    if (!read_line(file, line)) return false;
                    cursor = trim(line);
                    char *end; errno = 0;
                    unsigned long degrees = strtoul(cursor, &end, 10);
                    if (end == cursor || errno == ERANGE || degrees != (unsigned)latitude * 5) return false;
                    /* Pinned text uses a single-byte degree sign; also accept
                     * its UTF-8 representation without affecting numbers. */
                    if ((unsigned char)end[0] == 0xB0) ++end;
                    else if ((unsigned char)end[0] == 0xC2 && (unsigned char)end[1] == 0xB0) end += 2;
                    else return false;
                    cursor = end;
                    for (unsigned hour = 0; hour < 24; ++hour) {
                        if (!isspace((unsigned char)*cursor)) return false;
                        errno = 0;
                        double number = strtod(cursor, &end);
                        if (end == cursor || errno == ERANGE || !isfinite(number) || number <= 0) return false;
                        data->values[index_of(season, hour, latitude, range, decile)] = number;
                        cursor = end;
                    }
                    if (*trim(cursor)) return false;
                }
            }
    /* Only whitespace may follow the complete coefficient tables. */
    unsigned trailing;
    for (trailing = 0; trailing <= 256; ++trailing) {
        int character = fgetc(file);
        if (character == EOF) break;
        if (!isspace((unsigned char)character)) return false;
    }
    if (trailing > 256 || ferror(file)) return false;
    data->valid = true;
    return true;
}

bool hf_variability_value(const hf_variability_t *data, unsigned season,
                          unsigned hour, unsigned latitude, unsigned ssn_range,
                          unsigned decile, double *value)
{
    if (!data || !data->valid || !value || season >= 3 || hour >= 24 ||
        latitude >= 19 || ssn_range >= 3 || decile >= 2) return false;
    *value = data->values[index_of(season, hour, latitude, ssn_range, decile)];
    return true;
}
