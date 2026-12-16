#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include "hf_ionosphere.h"
#include "P533.h"

/* Host-only comparison against a separately built, pinned official library.
 * argv[1] = upstream data directory including trailing slash;
 * optional argv[2] = month 1..12 (default October). */
int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    long month = 10;
    if (argc == 3) {
        char *end;
        month = strtol(argv[2], &end, 10);
        assert(end != argv[2] && *end == '\0' && month >= 1 && month <= 12);
    }
    void *library = dlopen("libp533.so", RTLD_NOW); assert(library);
    int (*allocate)(struct PathData *) = dlsym(library, "AllocatePathMemory");
    int (*release)(struct PathData *) = dlsym(library, "FreePathMemory");
    int (*model)(struct PathData *) = dlsym(library, "P533");
    int (*read_maps)(int, float ****, float ****, char *, int) = dlsym(library, "ReadIonParametersBin");
    void (*reference_parameters)(struct ControlPt *, float ****, float ****, int, int) =
        dlsym(library, "IonosphericParameters");
    assert(allocate && release && read_maps && model && reference_parameters);
    struct PathData path = {0};
    /* The desktop engine resolves the noise-release callback inside P533(),
     * not AllocatePathMemory(). An intentionally invalid year initializes
     * that loader and exits validation without doing model calculations. */
    assert(model(&path) == RTN_ERRYEAR);
    assert(allocate(&path) == RTN_ALLOCATEP533OK);
    char directory[256]; assert(strlen(argv[1]) < sizeof(directory));
    snprintf(directory, sizeof(directory), "%s", argv[1]);
    assert(read_maps((int)month - 1, path.foF2, path.M3kF2, directory, 1) == RTN_READIONPARAOK);
    char filename[512]; snprintf(filename, sizeof(filename), "%sionos%02ld.bin", directory, month);
    FILE *file = fopen(filename, "rb"); assert(file && hf_ionosphere_validate(file));
    hf_ionosphere_cache_t cache;
    assert(sizeof(cache) <= 4096);
    assert(hf_ionosphere_cache_bind(&cache, file));
    unsigned compared = 0; float values[HF_ION_HOURS];
    for (unsigned map = 0; map < 2; ++map)
        for (unsigned ssn = 0; ssn < HF_ION_SSN_LEVELS; ++ssn)
            for (unsigned lon = 0; lon < HF_ION_LONGITUDES; ++lon)
                for (unsigned lat = 0; lat < HF_ION_LATITUDES; ++lat) {
                    assert(hf_ionosphere_read_block(file, map, ssn, lon, lat, values));
                    for (unsigned hour = 0; hour < HF_ION_HOURS; ++hour) {
                        float original = map ? path.M3kF2[hour][lon][lat][ssn] : path.foF2[hour][lon][lat][ssn];
                        assert(memcmp(&original, &values[hour], sizeof(original)) == 0); ++compared;
                        float cached;
                        assert(hf_ionosphere_cache_value(&cache, map, ssn, lon, lat, hour, &cached));
                        assert(memcmp(&original, &cached, sizeof(original)) == 0);
                    }
                }
    assert(compared == 2799456U);
    assert(cache.loads == compared / HF_ION_HOURS);
    assert(cache.hits == compared - cache.loads);
    /* FIFO eviction after capacity, then reuse every hour without I/O. */
    assert(hf_ionosphere_cache_bind(&cache, file));
    float cached = -123.0f;
    for (unsigned lat = 0; lat <= HF_ION_CACHE_BLOCKS; ++lat)
        assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, lat, 0, &cached));
    assert(cache.loads == HF_ION_CACHE_BLOCKS + 1);
    assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, &cached));
    assert(cache.loads == HF_ION_CACHE_BLOCKS + 2);
    for (unsigned hour = 0; hour < HF_ION_HOURS; ++hour)
        assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, hour, &cached));
    assert(cache.hits == HF_ION_HOURS);
    cached = -123.0f;
    uint64_t loads = cache.loads, hits = cache.hits;
    assert(!hf_ionosphere_cache_value(&cache, 2, 0, 0, 0, 0, &cached));
    assert(!hf_ionosphere_cache_value(&cache, 0, 2, 0, 0, 0, &cached));
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 241, 0, 0, &cached));
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 0, 121, 0, &cached));
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 24, &cached));
    assert(!hf_ionosphere_cache_value(NULL, 0, 0, 0, 0, 0, &cached));
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, NULL));
    assert(cached == -123.0f && cache.loads == loads && cache.hits == hits);
    assert(hf_ionosphere_cache_bind(&cache, file));
    assert(cache.loads == 0 && cache.hits == 0);
    assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, &cached));
    assert(cache.loads == 1 && cache.hits == 0);
    const double pi = 3.14159265358979323846;
    const double radians = 0.0174532925; /* pinned upstream conversion */
    const double latitudes[] = {-pi/2, -89.25*radians, -45.7*radians, -1.5*radians,
        -1e-10, 0, 1e-10, 1.5*radians, 42.79*radians, 89.25*radians, pi/2};
    const double longitudes[] = {-pi, -179.25*radians, -83.63*radians, -1.5*radians,
        -1e-10, 0, 1e-10, 1.5*radians, 10.2*radians, 179.25*radians, pi};
    const unsigned ssns[] = {0, 49, 80, 100, 160};
    unsigned interpolated = 0;
    for (unsigned lat = 0; lat < sizeof(latitudes)/sizeof(latitudes[0]); ++lat)
        for (unsigned lon = 0; lon < sizeof(longitudes)/sizeof(longitudes[0]); ++lon)
            for (unsigned hour = 0; hour < 24; ++hour)
                for (unsigned s = 0; s < sizeof(ssns)/sizeof(ssns[0]); ++s) {
                    struct ControlPt control = {0};
                    control.L.lat = latitudes[lat]; control.L.lng = longitudes[lon];
                    reference_parameters(&control, path.foF2, path.M3kF2, hour, ssns[s]);
                    hf_ionosphere_parameters_t result;
                    assert(hf_ionosphere_parameters(&cache, control.L.lat, control.L.lng, hour, ssns[s], &result));
                    assert(memcmp(&result.fo_f2, &control.foF2, sizeof(double)) == 0);
                    assert(memcmp(&result.m3000_f2, &control.M3kF2, sizeof(double)) == 0);
                    ++interpolated;
                }
    hf_ionosphere_parameters_t result = {-123, -456}, untouched = result;
    assert(!hf_ionosphere_parameters(&cache, NAN, 0, 0, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, 0, INFINITY, 0, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, pi, 0, 0, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, 0, pi+0.1, 0, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, 0, 0, 24, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, 0, 0, 0, 161, &result));
    assert(!hf_ionosphere_parameters(NULL, 0, 0, 0, 80, &result));
    assert(!hf_ionosphere_parameters(&cache, 0, 0, 0, 80, NULL));
    assert(memcmp(&result, &untouched, sizeof(result)) == 0);
    assert(!hf_ionosphere_read_block(file, 2, 0, 0, 0, values));
    assert(!hf_ionosphere_read_block(file, 0, 2, 0, 0, values));
    assert(!hf_ionosphere_read_block(file, 0, 0, 241, 0, values));
    assert(!hf_ionosphere_read_block(file, 0, 0, 0, 121, values));
    assert(!hf_ionosphere_read_block(NULL, 0, 0, 0, 0, values));
    FILE *empty = tmpfile(); assert(empty);
    /* Sparse, structurally valid second data file. Binding a different month
     * must not reuse the first file's cached values. Then emulate lost media
     * by truncating this temporary file, retaining a successfully cached block. */
    FILE *changed = tmpfile(); assert(changed);
    const long map_bytes = 5598912L;
    for (unsigned map = 0; map < 2; ++map) {
        unsigned char framing[5];
        long base = map * (map_bytes + 10);
        assert(fseek(file, base, SEEK_SET) == 0 && fread(framing, 1, 5, file) == 5);
        assert(fseek(changed, base, SEEK_SET) == 0 && fwrite(framing, 1, 5, changed) == 5);
        assert(fseek(file, base + 5 + map_bytes, SEEK_SET) == 0 && fread(framing, 1, 5, file) == 5);
        assert(fseek(changed, base + 5 + map_bytes, SEEK_SET) == 0 && fwrite(framing, 1, 5, changed) == 5);
    }
    const unsigned char replacement[4] = {0, 0, 0x80, 0x3F}; /* binary32 1.0 */
    assert(fseek(changed, 5, SEEK_SET) == 0 && fwrite(replacement, 1, 4, changed) == 4);
    assert(fflush(changed) == 0);
    assert(hf_ionosphere_cache_bind(&cache, changed));
    assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, &cached));
    assert(cached == 1.0f && cache.loads == 1 && cache.hits == 0);
    assert(ftruncate(fileno(changed), 0) == 0);
    /* Discard libc read-ahead before testing a different uncached block. */
    assert(fseek(changed, 0, SEEK_SET) == 0);
    cached = -123.0f;
    hf_ionosphere_cache_t before_failure = cache;
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 1, 0, 0, &cached));
    assert(cached == -123.0f && memcmp(&cache, &before_failure, sizeof(cache)) == 0);
    assert(hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, &cached));
    assert(cached == 1.0f && cache.hits == 1 && cache.loads == 1);
    assert(!hf_ionosphere_cache_bind(&cache, changed));
    assert(!cache.file && !cache.hits && !cache.loads);
    assert(!hf_ionosphere_parameters(&cache, 0, 0, 0, 80, &result));
    assert(memcmp(&result, &untouched, sizeof(result)) == 0);
    fclose(changed);
    assert(!hf_ionosphere_cache_bind(&cache, empty));
    cached = -123.0f;
    assert(!hf_ionosphere_cache_value(&cache, 0, 0, 0, 0, 0, &cached));
    assert(cached == -123.0f && !cache.file && !cache.loads && !cache.hits);
    memset(values, 0xA5, sizeof(values)); float unchanged[HF_ION_HOURS]; memcpy(unchanged, values, sizeof(values));
    assert(!hf_ionosphere_validate(empty));
    assert(!hf_ionosphere_read_block(empty, 0, 0, 0, 0, values));
    assert(memcmp(values, unchanged, sizeof(values)) == 0);
    fclose(empty); fclose(file); assert(release(&path) == RTN_PATHFREED); dlclose(library);
    printf("HF ionosphere month %02ld passed: %u direct/cached values and %u interpolations match reference bit-for-bit; cache %zu bytes.\n", month, compared, interpolated, sizeof(cache));
}
