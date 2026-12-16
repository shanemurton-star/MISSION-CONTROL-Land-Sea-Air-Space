#include "hf_antenna.h"
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool read_line(FILE *file, char line[256])
{
    return fgets(line, 256, file) && !ferror(file) && (strchr(line, '\n') || feof(file));
}

static bool numbers(FILE *file, double *values, unsigned count, bool allow_comment)
{
    char line[256];
    if (!read_line(file, line)) return false;
    char *cursor = line;
    for (unsigned i = 0; i < count; ++i) {
        char *end; errno = 0;
        values[i] = strtod(cursor, &end);
        if (cursor == end || errno == ERANGE || !isfinite(values[i])) return false;
        cursor = end;
    }
    while (isspace((unsigned char)*cursor)) ++cursor;
    /* Fixed-width gains can have adjacent negative values with no spaces. */
    return allow_comment || !*cursor;
}

bool hf_antenna_load_type14(hf_antenna_t *antenna, FILE *file)
{
    if (!antenna) return false;
    antenna->valid = false;
    if (!file || fseek(file, 0, SEEK_SET)) return false;
    char name[256]; double value;
    if (!read_line(file, name) || !numbers(file, &value, 1, true) || value != 3) return false;
    double max_gain;
    if (!numbers(file, &max_gain, 1, true) || !numbers(file, &value, 1, true) || value != 14 ||
        !numbers(file, &value, 1, true) || value < 1 || value > 30) return false;
    for (unsigned frequency = 0; frequency < 30; ++frequency) {
        double first[12];
        if (!numbers(file, first, 12, false) || first[0] != frequency + 1) return false;
        antenna->frequencies[frequency] = first[0];
        memcpy(antenna->gain[frequency], first + 2, 10 * sizeof(double));
        for (unsigned elevation = 10; elevation < 90; elevation += 10)
            if (!numbers(file, antenna->gain[frequency] + elevation, 10, false)) return false;
        if (!numbers(file, antenna->gain[frequency] + 90, 1, false)) return false;
        if (max_gain != 0)
            for (unsigned elevation = 0; elevation <= 90; ++elevation) {
                antenna->gain[frequency][elevation] += max_gain;
                if (!isfinite(antenna->gain[frequency][elevation])) return false;
            }
    }
    unsigned trailing;
    for (trailing = 0; trailing <= 256; ++trailing) {
        int character = fgetc(file);
        if (character == EOF) break;
        if (!isspace((unsigned char)character)) return false;
    }
    if (trailing > 256 || ferror(file)) return false;
    antenna->valid = true;
    return true;
}

bool hf_antenna_gain(const hf_antenna_t *antenna, double frequency_mhz,
                     double bearing_degrees, double elevation_degrees, double *gain)
{
    if (!antenna || !antenna->valid || !gain || !isfinite(frequency_mhz) ||
        frequency_mhz < 1.6 || frequency_mhz > 30 || !isfinite(bearing_degrees) ||
        bearing_degrees < 0 || bearing_degrees > 360 || !isfinite(elevation_degrees) ||
        elevation_degrees < 0 || elevation_degrees > 90) return false;
    unsigned selected = 0;
    double closest = DBL_MAX;
    for (unsigned i = 0; i < 30; ++i) {
        double difference = fabs(antenna->frequencies[i] - frequency_mhz);
        if (difference < closest) { closest = difference; selected = i; }
    }
    double lower = antenna->gain[selected][(unsigned)floor(elevation_degrees)];
    double upper = antenna->gain[selected][(unsigned)ceil(elevation_degrees)];
    double r = elevation_degrees - (int)elevation_degrees;
    double c = bearing_degrees - (int)bearing_degrees;
    *gain = lower * ((1.0 - r) * (1.0 - c)) + upper * (r * (1.0 - c)) +
            lower * ((1.0 - r) * c) + upper * (r * c);
    return true;
}
