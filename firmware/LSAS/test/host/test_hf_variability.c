#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hf_variability.h"
#include "P533.h"

static FILE *fixture(unsigned fault)
{
    FILE *file = tmpfile(); assert(file);
    fputs(fault == 1 ? "WRONG\n" : "ITU-R P.1239-2\n", file);
    fputs("TABLE 2 and TABLE 3\n", file);
    const char *seasons[] = {"winter", "equinox", "summer"};
    const char *ranges[] = {"R12 < 50", "50 <= R12 <= 100", "R12 > 100"};
    for (unsigned d = 0; d < 2; ++d)
        for (unsigned s = 0; s < 3; ++s)
            for (unsigned r = 0; r < 3; ++r) {
                fputs(!d && !s && !r ? "Lower and Upper decile factors for within-the-month variations of foF2\n" : "\n", file);
                fprintf(file, "%c) foF2 variability: %s decile, %s, %s\n", 'a' + s * 3 + r,
                    d ? "upper" : "lower", fault == 6 && d == 1 && s == 2 ? "winter" : seasons[s], ranges[r]);
                fputs("Lat. Local time (h)\n", file);
                for (unsigned h = 0; h < 24; ++h) fprintf(file, " %02u", fault == 3 && h == 12 ? 13 : h);
                fputs("\n", file);
                for (int lat = 18; lat >= 0; --lat) {
                    fprintf(file, "%u%s", fault == 2 && lat == 18 ? 85 : lat * 5,
                        fault == 12 ? "\xC2\xB0" : "\xB0");
                    for (unsigned h = 0; h < (fault == 4 ? 23U : 24U); ++h) {
                        const char *number = fault == 5 && h == 10 ? "NaN" :
                            fault == 10 && h == 10 ? "0" : fault == 11 && h == 10 ? "Inf" : "0.8";
                        fprintf(file, " %s", number);
                    }
                    if (fault == 9) for (unsigned i = 0; i < 300; ++i) fputc(' ', file);
                    fputs("\n", file);
                }
            }
    if (fault == 8) fputs("EXTRA DATA\n", file);
    if (fault == 13) for (unsigned i = 0; i < 300; ++i) fputc(' ', file);
    assert(fflush(file) == 0);
    if (fault == 7) assert(ftruncate(fileno(file), ftell(file) / 2) == 0);
    return file;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    void *library = dlopen("libp533.so", RTLD_NOW); assert(library);
    int (*allocate)(struct PathData *) = dlsym(library, "AllocatePathMemory");
    int (*release)(struct PathData *) = dlsym(library, "FreePathMemory");
    int (*model)(struct PathData *) = dlsym(library, "P533");
    int (*read_reference)(struct PathData *, const char *) = dlsym(library, "ReadP1239");
    assert(allocate && release && model && read_reference);
    struct PathData path = {0};
    assert(model(&path) == RTN_ERRYEAR); /* initialize desktop cleanup callback */
    assert(allocate(&path) == RTN_ALLOCATEP533OK);
    assert(read_reference(&path, argv[1]) == RTN_READP1239OK);
    char name[512];
    assert(snprintf(name, sizeof(name), "%sP1239-3 Decile Factors.txt", argv[1]) < (int)sizeof(name));
    FILE *file = fopen(name, "rb"); assert(file);
    hf_variability_t *data = calloc(1, sizeof(*data)); assert(data);
    assert(sizeof(*data) <= 66 * 1024);
    assert(hf_variability_load(data, file)); fclose(file);
    unsigned compared = 0;
    for (unsigned s = 0; s < 3; ++s)
        for (unsigned h = 0; h < 24; ++h)
            for (unsigned lat = 0; lat < 19; ++lat)
                for (unsigned r = 0; r < 3; ++r)
                    for (unsigned d = 0; d < 2; ++d) {
                        double value;
                        assert(hf_variability_value(data, s, h, lat, r, d, &value));
                        assert(memcmp(&value, &path.foF2var[s][h][lat][r][d], sizeof(value)) == 0);
                        ++compared;
                    }
    double value = -123;
    assert(!hf_variability_value(data, 3, 0, 0, 0, 0, &value));
    assert(!hf_variability_value(data, 0, 24, 0, 0, 0, &value));
    assert(!hf_variability_value(data, 0, 0, 19, 0, 0, &value));
    assert(!hf_variability_value(data, 0, 0, 0, 3, 0, &value));
    assert(!hf_variability_value(data, 0, 0, 0, 0, 2, &value));
    assert(!hf_variability_value(NULL, 0, 0, 0, 0, 0, &value));
    assert(!hf_variability_value(data, 0, 0, 0, 0, 0, NULL));
    assert(value == -123);
    for (unsigned fault = 0; fault <= 13; ++fault) {
        file = fixture(fault);
        bool expected = fault == 0 || fault == 12;
        assert(hf_variability_load(data, file) == expected && data->valid == expected);
        if (expected) {
            assert(hf_variability_value(data, 2, 23, 18, 2, 1, &value) && value == 0.8);
        } else {
            value = -123;
            assert(!hf_variability_value(data, 0, 0, 0, 0, 0, &value) && value == -123);
        }
        fclose(file);
    }
    assert(!hf_variability_load(data, NULL) && !data->valid);
    assert(!hf_variability_load(NULL, NULL));
    printf("HF variability tests passed: %u values match official loader bit-for-bit; block %zu bytes.\n", compared, sizeof(*data));
    free(data); assert(release(&path) == RTN_PATHFREED); dlclose(library);
}
