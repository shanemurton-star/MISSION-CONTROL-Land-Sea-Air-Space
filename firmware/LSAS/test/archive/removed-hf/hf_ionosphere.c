#include "hf_ionosphere.h"
#include <float.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

_Static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
               "ITU ionosphere files require IEEE binary32 floats");

#define MAP_BYTES (HF_ION_HOURS * HF_ION_LONGITUDES * HF_ION_LATITUDES * HF_ION_SSN_LEVELS * 4U)

static uint32_t little_u32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

bool hf_ionosphere_validate(FILE *file)
{
    if (!file || fseek(file, 0, SEEK_END) || ftell(file) != (long)(2U * MAP_BYTES + 20U)) return false;
    for (unsigned map = 0; map < 2; ++map) {
        unsigned char header[5], tail[5];
        long offset = (long)(map * (MAP_BYTES + 10U));
        if (fseek(file, offset, SEEK_SET) || fread(header, 1, 5, file) != 5 ||
            fseek(file, offset + 5 + MAP_BYTES, SEEK_SET) || fread(tail, 1, 5, file) != 5 ||
            header[0] != 0xFF || little_u32(header + 1) != MAP_BYTES ||
            little_u32(tail) != MAP_BYTES || tail[4] != 0xFF) return false;
    }
    return true;
}

bool hf_ionosphere_read_block(FILE *file, unsigned map, unsigned ssn,
                              unsigned longitude, unsigned latitude,
                              float hours[HF_ION_HOURS])
{
    if (!file || !hours || map >= 2 || ssn >= HF_ION_SSN_LEVELS ||
        longitude >= HF_ION_LONGITUDES || latitude >= HF_ION_LATITUDES) return false;
    long offset = (long)(map * (MAP_BYTES + 10U) + 5U +
        ((ssn * HF_ION_LONGITUDES + longitude) * HF_ION_LATITUDES + latitude) * HF_ION_HOURS * 4U);
    unsigned char bytes[HF_ION_HOURS * 4U];
    if (fseek(file, offset, SEEK_SET) || fread(bytes, 1, sizeof(bytes), file) != sizeof(bytes)) return false;
    for (unsigned hour = 0; hour < HF_ION_HOURS; ++hour) {
        uint32_t bits = little_u32(bytes + hour * 4U);
        memcpy(&hours[hour], &bits, sizeof(bits));
    }
    return true;
}

bool hf_ionosphere_cache_bind(hf_ionosphere_cache_t *cache, FILE *file)
{
    if (!cache) return false;
    memset(cache, 0, sizeof(*cache));
    if (!hf_ionosphere_validate(file)) return false;
    cache->file = file;
    return true;
}

bool hf_ionosphere_cache_value(hf_ionosphere_cache_t *cache, unsigned map,
                               unsigned ssn, unsigned longitude,
                               unsigned latitude, unsigned hour, float *value)
{
    if (!cache || !cache->file || !value || map >= 2 ||
        ssn >= HF_ION_SSN_LEVELS || longitude >= HF_ION_LONGITUDES ||
        latitude >= HF_ION_LATITUDES || hour >= HF_ION_HOURS) return false;
    for (unsigned i = 0; i < HF_ION_CACHE_BLOCKS; ++i) {
        const hf_ionosphere_cache_entry_t *entry = &cache->entries[i];
        if (entry->valid && entry->map == map && entry->ssn == ssn &&
            entry->longitude == longitude && entry->latitude == latitude) {
            *value = entry->hours[hour];
            ++cache->hits;
            return true;
        }
    }
    float hours[HF_ION_HOURS];
    if (!hf_ionosphere_read_block(cache->file, map, ssn, longitude, latitude, hours)) return false;
    hf_ionosphere_cache_entry_t *entry = &cache->entries[cache->next];
    memcpy(entry->hours, hours, sizeof(hours));
    entry->map = map;
    entry->ssn = ssn;
    entry->longitude = longitude;
    entry->latitude = latitude;
    entry->valid = true;
    cache->next = (cache->next + 1U) % HF_ION_CACHE_BLOCKS;
    ++cache->loads;
    *value = hours[hour];
    return true;
}

static double interpolate(double ll, double lr, double ul, double ur, double r, double c)
{
    return ll * ((1.0 - r) * (1.0 - c)) + ul * (r * (1.0 - c)) +
           lr * ((1.0 - r) * c) + ur * (r * c);
}

bool hf_ionosphere_parameters(hf_ionosphere_cache_t *cache, double latitude,
                              double longitude, unsigned hour, unsigned ssn,
                              hf_ionosphere_parameters_t *parameters)
{
    const double pi = 3.14159265358979323846;
    /* Pinned Common.h D2R is deliberately rounded; preserve its exact grid. */
    const double increment = 1.5 * 0.0174532925;
    if (!parameters || !isfinite(latitude) || !isfinite(longitude) ||
        fabs(latitude) > pi / 2.0 || fabs(longitude) > pi || hour >= 24 || ssn > 160) return false;
    int j = 120 + (int)(longitude / increment);
    int k = 60 + (int)(latitude / increment);
    int west = longitude >= 0 ? j : j - 1;
    int east = longitude >= 0 ? j + 1 : j;
    int south = latitude >= 0 ? k : k - 1;
    int north = latitude >= 0 ? k + 1 : k;
    if (west < 0) west = 240;
    if (east > 240) east = 0;
    if (south < 0) south = 0;
    if (north > 120) north = 120;
    double r = fabs(latitude / increment) - (int)fabs(latitude / increment);
    double c = fabs(longitude / increment) - (int)fabs(longitude / increment);
    double result[2];
    for (unsigned map = 0; map < 2; ++map) {
        double levels[2];
        for (unsigned level = 0; level < 2; ++level) {
            float ll, lr, ul, ur;
            if (!hf_ionosphere_cache_value(cache, map, level, west, south, hour, &ll) ||
                !hf_ionosphere_cache_value(cache, map, level, east, south, hour, &lr) ||
                !hf_ionosphere_cache_value(cache, map, level, west, north, hour, &ul) ||
                !hf_ionosphere_cache_value(cache, map, level, east, north, hour, &ur)) return false;
            levels[level] = interpolate(ll, lr, ul, ur, r, c);
        }
        result[map] = (levels[1] * ssn + levels[0] * (100.0 - ssn)) / 100.0;
    }
    *parameters = (hf_ionosphere_parameters_t){result[0], result[1]};
    return true;
}
