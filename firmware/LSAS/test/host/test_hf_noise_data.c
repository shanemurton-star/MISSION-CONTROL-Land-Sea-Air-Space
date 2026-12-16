#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hf_noise_data.h"
#include "Noise.h"

/* Host-only view of contiguous storage, retaining the official pointer ABI.
 * The embedded port will use direct array access, not the desktop allocator. */
typedef struct {
    double *fakp_rows[6][16], **fakp_planes[6];
    double *fakabp_rows[6], *fam_rows[12];
    double *dud_rows[5][12], **dud_planes[5];
} coefficient_view_t;

static void bind_view(struct NoiseParams *noise, hf_noise_data_t *data, coefficient_view_t *view)
{
    assert(data->valid);
    for (unsigned i = 0; i < 6; ++i) {
        view->fakp_planes[i] = view->fakp_rows[i];
        for (unsigned j = 0; j < 16; ++j)
            view->fakp_rows[i][j] = data->fakp + (i * 16 + j) * 29;
        view->fakabp_rows[i] = data->fakabp + i * 2;
    }
    for (unsigned i = 0; i < 5; ++i) {
        view->dud_planes[i] = view->dud_rows[i];
        for (unsigned j = 0; j < 12; ++j)
            view->dud_rows[i][j] = data->dud + (i * 12 + j) * 5;
    }
    for (unsigned i = 0; i < 12; ++i) view->fam_rows[i] = data->fam + i * 14;
    noise->fakp = view->fakp_planes;
    noise->fakabp = view->fakabp_rows;
    noise->dud = view->dud_planes;
    noise->fam = view->fam_rows;
}

static void compare_output(const struct NoiseParams *reference, const struct NoiseParams *adapted)
{
#define SAME(field) assert(isfinite(adapted->field) && memcmp(&reference->field, &adapted->field, sizeof(double)) == 0)
    SAME(FaA); SAME(DuA); SAME(DlA); SAME(FaM); SAME(DuM); SAME(DlM);
    SAME(FaG); SAME(DuG); SAME(DlG); SAME(DuT); SAME(DlT); SAME(FamT);
#undef SAME
}

static FILE *bad_fixture(const char *header, const char *section, const char *numbers)
{
    FILE *file = tmpfile(); assert(file);
    assert(fputs(header, file) >= 0);
    for (unsigned i = 0; i < 1563; ++i) assert(fputs("\n", file) >= 0);
    assert(fputs(section, file) >= 0 && fputs(numbers, file) >= 0);
    assert(fflush(file) == 0);
    return file;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    void *library = dlopen("libp372.so", RTLD_NOW); assert(library);
    int (*allocate)(struct NoiseParams *) = dlsym(library, "AllocateNoiseMemory");
    int (*release)(struct NoiseParams *) = dlsym(library, "FreeNoiseMemory");
    int (*read_data)(struct NoiseParams *, const char *, int) = dlsym(library, "ReadFamDud");
    int (*calculate)(struct NoiseParams *, int, double, double, double) = dlsym(library, "Noise");
    void (*initialize)(struct NoiseParams *) = dlsym(library, "InitializeNoise");
    assert(allocate && release && read_data && calculate && initialize);
    struct NoiseParams reference = {0};
    assert(allocate(&reference) == RTN_ALLOCATEP372OK);
    hf_noise_data_t *data = calloc(1, sizeof(*data)); assert(data);
    assert(sizeof(*data) <= 27 * 1024);
    unsigned compared = 0, calculations = 0;
    const double latitudes[] = {42.79, -33.9, 0, 70, -70};
    const double longitudes[] = {-83.63, 151.2, 0, 179, -179};
    const double frequencies[] = {3.6, 7.1, 10.12, 14.1, 18.1, 21.1, 24.93, 28.1};
    for (unsigned month = 1; month <= 12; ++month) {
        assert(read_data(&reference, argv[1], month - 1) == RTN_READFAMDUDOK);
        char filename[512];
        assert(snprintf(filename, sizeof(filename), "%sCOEFF%02uW.txt", argv[1], month) < (int)sizeof(filename));
        FILE *file = fopen(filename, "rb"); assert(file);
        assert(hf_noise_data_load(data, file, month) && data->valid && data->month == month);
        for (unsigned i = 0; i < 6; ++i) {
            for (unsigned j = 0; j < 16; ++j)
                for (unsigned k = 0; k < 29; ++k) {
                    assert(memcmp(&reference.fakp[i][j][k], &data->fakp[(i * 16 + j) * 29 + k], sizeof(double)) == 0);
                    ++compared;
                }
            for (unsigned k = 0; k < 2; ++k) {
                assert(memcmp(&reference.fakabp[i][k], &data->fakabp[i * 2 + k], sizeof(double)) == 0);
                ++compared;
            }
        }
        for (unsigned i = 0; i < 5; ++i)
            for (unsigned j = 0; j < 12; ++j)
                for (unsigned k = 0; k < 5; ++k) {
                    assert(memcmp(&reference.dud[i][j][k], &data->dud[(i * 12 + j) * 5 + k], sizeof(double)) == 0);
                    ++compared;
                }
        for (unsigned i = 0; i < 12; ++i)
            for (unsigned k = 0; k < 14; ++k) {
                assert(memcmp(&reference.fam[i][k], &data->fam[i * 14 + k], sizeof(double)) == 0);
                ++compared;
            }
        struct NoiseParams adapted = {0}; coefficient_view_t view;
        bind_view(&adapted, data, &view);
        for (unsigned location = 0; location < 5; ++location)
            for (unsigned hour = 0; hour < 24; ++hour)
                for (unsigned f = 0; f < 8; ++f)
                    for (unsigned environment = 0; environment < 6; ++environment) {
                        initialize(&reference); initialize(&adapted);
                        reference.ManMadeNoise = adapted.ManMadeNoise = environment;
                        double lat = latitudes[location] * 0.0174532925;
                        double lon = longitudes[location] * 0.0174532925;
                        assert(calculate(&reference, hour, lon, lat, frequencies[f]) == RTN_NOISEOK);
                        assert(calculate(&adapted, hour, lon, lat, frequencies[f]) == RTN_NOISEOK);
                        compare_output(&reference, &adapted); ++calculations;
                    }
        assert(!hf_noise_data_load(data, file, month == 12 ? 1 : month + 1));
        assert(!data->valid && data->month == 0);
        fclose(file);
    }
    const char *bad_numbers[] = {"NaN 0 0 0 0\n", "Inf 0 0 0 0\n", "1e999 0 0 0 0\n",
        "1e-999 0 0 0 0\n", "0 0 0 0\n", "0 0 0 0 0 0\n", "0 0 0 0 0 garbage\n",
        "0-1 0 0 0\n", ""};
    for (unsigned i = 0; i < sizeof(bad_numbers)/sizeof(bad_numbers[0]); ++i) {
        FILE *file = bad_fixture("month = 10 ITU Ionospheric coefficients\n", "fakp(29,16,6)\n", bad_numbers[i]);
        data->valid = true; data->month = 1;
        assert(!hf_noise_data_load(data, file, 10) && !data->valid && !data->month);
        fclose(file);
    }
    FILE *wrong = bad_fixture("month = 10 ITU Ionospheric coefficients extra\n", "fakp(29,16,6)\n", "");
    assert(!hf_noise_data_load(data, wrong, 10)); fclose(wrong);
    wrong = bad_fixture("month = 999999999999999999999999999999999999999 ITU Ionospheric coefficients\n", "fakp(29,16,6)\n", "");
    assert(!hf_noise_data_load(data, wrong, 10)); fclose(wrong);
    wrong = bad_fixture("month = 10 ITU Ionospheric coefficients\n", "fam(14,12)\n", "");
    assert(!hf_noise_data_load(data, wrong, 10)); fclose(wrong);
    char too_long[300]; memset(too_long, '0', sizeof(too_long)); too_long[298] = '\n'; too_long[299] = 0;
    wrong = bad_fixture("month = 10 ITU Ionospheric coefficients\n", "fakp(29,16,6)\n", too_long);
    assert(!hf_noise_data_load(data, wrong, 10)); fclose(wrong);
    assert(!hf_noise_data_load(data, NULL, 10) && !data->valid);
    assert(!hf_noise_data_load(data, NULL, 0));
    assert(!hf_noise_data_load(data, NULL, 13));
    assert(!hf_noise_data_load(NULL, NULL, 10));
    assert(compared == 39168 && calculations == 69120);
    printf("HF noise tests passed: %u coefficients and %u calculations match official results bit-for-bit; block %zu bytes.\n", compared, calculations, sizeof(*data));
    free(data); assert(release(&reference) == RTN_NOISEFREED); dlclose(library);
}
