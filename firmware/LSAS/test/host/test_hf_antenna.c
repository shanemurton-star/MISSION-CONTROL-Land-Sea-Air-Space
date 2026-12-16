#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hf_antenna.h"
#include "P533.h"

/* Synthetic reference fixture, NOT a calibrated physical antenna. */
static FILE *fixture(double offset, unsigned fault)
{
    FILE *file = tmpfile(); assert(file);
    fprintf(file, "Host comparison pattern\n3 parameters\n%.3f [ 1] Max Gain\n%u [ 2] Antenna Type\n14.0 [ 3] Frequency\n", offset, fault == 1 ? 13 : 14);
    for (unsigned f = 1; f <= 30; ++f) {
        fprintf(file, "%2u -0.57", fault == 2 && f == 10 ? 11 : f);
        for (unsigned e = 0; e <= 90; ++e) {
            if (e && e % 10 == 0) fputs("\n", file);
            double gain = e < 2 ? -99.999 : f * 0.125 - e * 0.7;
            if (fault == 3 && f == 1 && e == 0) fputs(" NaN", file);
            else fprintf(file, "%7.3f", gain); /* adjacent negatives test */
        }
        fputs("\n", file);
    }
    if (fault == 5) fputs("EXTRA DATA\n", file);
    if (fault == 6) for (unsigned i = 0; i < 300; ++i) fputc(' ', file);
    assert(fflush(file) == 0);
    if (fault == 4) assert(ftruncate(fileno(file), ftell(file) / 2) == 0);
    return file;
}

static void free_reference(struct Antenna *antenna)
{
    for (int f = 0; f < antenna->freqn; ++f) {
        for (unsigned a = 0; a < 360; ++a) free(antenna->pattern[f][a]);
        free(antenna->pattern[f]);
    }
    free(antenna->pattern); free(antenna->freqs);
}

int main(void)
{
    void *library = dlopen("libp533.so", RTLD_NOW); assert(library);
    int (*read_reference)(struct Antenna *, FILE *, int) = dlsym(library, "ReadType14");
    double (*reference_gain)(struct PathData, struct Antenna, double, int) = dlsym(library, "AntennaGain");
    double (*bearing)(struct Location, struct Location, int) = dlsym(library, "Bearing");
    assert(read_reference && reference_gain && bearing);
    hf_antenna_t *antenna = calloc(1, sizeof(*antenna)); assert(antenna);
    assert(sizeof(*antenna) <= 22 * 1024);
    unsigned compared = 0, calculations = 0;
    const double frequencies[] = {1.6, 2, 2.5, 3.6, 7.1, 10.12, 14.5, 18.1, 24.93, 30};
    const double elevations[] = {0, .01, .5, 7, 8.7, 45.5, 89.99, 90};
    const double points[][4] = {{42.79,-83.63,50,10}, {-33.9,151.2,40,-74},
        {0,0,70,179}, {-70,-179,70,179}};
    const double d2r = 0.0174532925, r2d = 57.2957795;
    for (unsigned offset = 0; offset < 2; ++offset) {
        FILE *file = fixture(offset ? 3.25 : 0, 0);
        rewind(file);
        struct Antenna reference = {0};
        assert(read_reference(&reference, file, 1) == RTN_READANTENNAPATTERNSOK);
        assert(hf_antenna_load_type14(antenna, file));
        for (unsigned f = 0; f < 30; ++f) {
            assert(memcmp(&reference.freqs[f], &antenna->frequencies[f], sizeof(double)) == 0);
            for (unsigned azimuth = 0; azimuth < 360; ++azimuth)
                for (unsigned elevation = 0; elevation <= 90; ++elevation) {
                    assert(memcmp(&reference.pattern[f][azimuth][elevation], &antenna->gain[f][elevation], sizeof(double)) == 0);
                    ++compared;
                }
        }
        for (unsigned p = 0; p < 4; ++p)
            for (unsigned path_type = 0; path_type < 2; ++path_type)
                for (unsigned direction = TXTORX; direction <= RXTOTX; ++direction)
                    for (unsigned f = 0; f < 10; ++f)
                        for (unsigned e = 0; e < 8; ++e) {
                            struct PathData path = {0}; path.SorL = path_type; path.frequency = frequencies[f];
                            path.L_tx.lat = points[p][0] * d2r; path.L_tx.lng = points[p][1] * d2r;
                            path.L_rx.lat = points[p][2] * d2r; path.L_rx.lng = points[p][3] * d2r;
                            double delta = elevations[e] * d2r;
                            double b = direction == TXTORX ? bearing(path.L_tx, path.L_rx, path.SorL) :
                                bearing(path.L_rx, path.L_tx, path.SorL);
                            double original = reference_gain(path, reference, delta, direction), value;
                            assert(hf_antenna_gain(antenna, path.frequency, b * r2d, delta * r2d, &value));
                            assert(memcmp(&original, &value, sizeof(double)) == 0); ++calculations;
                        }
        free_reference(&reference); fclose(file);
    }
    double untouched = -123;
    assert(!hf_antenna_gain(antenna, NAN, 0, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 1, 0, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 31, 0, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 14, -1, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 14, 361, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 14, INFINITY, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 14, 0, -1, &untouched));
    assert(!hf_antenna_gain(antenna, 14, 0, 91, &untouched));
    assert(!hf_antenna_gain(antenna, 14, 0, NAN, &untouched));
    assert(!hf_antenna_gain(NULL, 14, 0, 0, &untouched));
    assert(!hf_antenna_gain(antenna, 14, 0, 0, NULL));
    assert(untouched == -123);
    for (unsigned fault = 1; fault <= 6; ++fault) {
        FILE *file = fixture(0, fault);
        assert(!hf_antenna_load_type14(antenna, file) && !antenna->valid);
        assert(!hf_antenna_gain(antenna, 14, 0, 0, &untouched) && untouched == -123);
        fclose(file);
    }
    assert(!hf_antenna_load_type14(antenna, NULL) && !antenna->valid);
    assert(!hf_antenna_load_type14(NULL, NULL));
    assert(compared == 1965600 && calculations == 2560);
    printf("HF antenna tests passed: %u repeated values and %u gains match official reference bit-for-bit; block %zu bytes.\n", compared, calculations, sizeof(*antenna));
    free(antenna); dlclose(library);
}
