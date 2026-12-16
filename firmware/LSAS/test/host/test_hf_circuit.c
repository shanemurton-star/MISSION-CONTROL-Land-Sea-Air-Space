#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hf_port.h"

static unsigned comparisons;
static FILE *antenna_fixture(double offset)
{
    FILE *file = tmpfile(); assert(file);
    fprintf(file,"Synthetic circuit test pattern\n3 parameters\n%.3f [ 1] Max Gain\n14 [ 2] Antenna Type\n14.0 [ 3] Frequency\n",offset);
    for (unsigned f=1; f<=30; ++f) {
        fprintf(file,"%u -0.57",f);
        for (unsigned e=0; e<=90; ++e) {
            if (e && e%10==0) fputs("\n",file);
            fprintf(file," %8.3f",f*0.125-e*0.7);
        }
        fputs("\n",file);
    }
    assert(fflush(file)==0); rewind(file); return file;
}

static void free_antenna(struct Antenna *antenna)
{
    for (int f=0; f<antenna->freqn; ++f) {
        for (unsigned a=0; a<360; ++a) free(antenna->pattern[f][a]);
        free(antenna->pattern[f]);
    }
    free(antenna->pattern); free(antenna->freqs);
    memset(antenna,0,sizeof(*antenna));
}
static void compare(const struct PathData *a, const struct PathData *b)
{
#define SAME(field) do { if (!isfinite(a->field) || !isfinite(b->field) || memcmp(&a->field, &b->field, sizeof(double))) { \
    fprintf(stderr, "Mismatch %s reference=%.17g port=%.17g month=%d hour=%d frequency=%.2f distance=%.2f\n", \
        #field, a->field, b->field, a->month+1, a->hour, a->frequency, a->distance); abort(); } ++comparisons; } while (0)
    SAME(distance); SAME(BMUF); SAME(MUF50); SAME(MUF90); SAME(MUF10);
    SAME(OPMUF); SAME(Pr); SAME(SNR); SAME(BCR); SAME(OCR); SAME(OCRs); SAME(Grw);
    SAME(noiseP.FaA); SAME(noiseP.DuA); SAME(noiseP.DlA);
    SAME(noiseP.FaM); SAME(noiseP.DuM); SAME(noiseP.DlM);
    SAME(noiseP.FaG); SAME(noiseP.DuG); SAME(noiseP.DlG);
    SAME(noiseP.FamT); SAME(noiseP.DuT); SAME(noiseP.DlT);
#undef SAME
}

int main(int argc, char **argv)
{
    assert(argc == 3); /* official data directory, isolated port dylib */
    void *original = dlopen("libp533.so", RTLD_NOW | RTLD_LOCAL);
    void *noise_library = dlopen("libp372.so", RTLD_NOW | RTLD_LOCAL);
    void *ported = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!original || !noise_library || !ported) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    int (*allocate)(struct PathData *) = dlsym(original, "AllocatePathMemory");
    int (*release)(struct PathData *) = dlsym(original, "FreePathMemory");
    int (*calculate_reference)(struct PathData *) = dlsym(original, "P533");
    int (*path_size)(void) = dlsym(original, "sizeofPathDataStruct");
    int (*read_maps)(int,float ****,float ****,char *,int) = dlsym(original, "ReadIonParametersBin");
    int (*read_var)(struct PathData *,const char *) = dlsym(original, "ReadP1239");
    int (*read_noise)(struct NoiseParams *,const char *,int) = dlsym(noise_library, "ReadFamDud");
    void (*isotropic)(struct Antenna *,double,int) = dlsym(original, "IsotropicPattern");
    int (*read_antenna)(struct Antenna *,FILE *,int) = dlsym(original,"ReadType14");
    int (*calculate_port)(struct PathData *) = dlsym(ported, "hf_port_calculate");
    bool (*bind_noise)(struct NoiseParams *,hf_noise_data_t *,hf_port_noise_view_t *) = dlsym(ported, "hf_port_bind_noise");
    assert(allocate && release && calculate_reference && path_size && read_maps && read_var && read_noise && isotropic && read_antenna && calculate_port && bind_noise);
    assert(offsetof(struct PathData, hf_ionosphere) == (unsigned)path_size());
    struct PathData *reference = calloc(1, sizeof(*reference)), *port = calloc(1, sizeof(*port));
    hf_variability_t *variability = calloc(1, sizeof(*variability));
    hf_noise_data_t *noise = calloc(1, sizeof(*noise));
    hf_ionosphere_cache_t *cache = calloc(1, sizeof(*cache));
    hf_port_noise_view_t *view = calloc(1, sizeof(*view));
    struct hf_port_workspace *workspace = calloc(1, sizeof(*workspace));
    assert(workspace);
    memset(workspace, 0xA5, sizeof(*workspace)); /* Require calculation initialization, not zero-filled scratch. */
    assert(reference && port && variability && noise && cache && view);
    assert(calculate_reference(reference) == RTN_ERRYEAR);
    assert(allocate(reference) == RTN_ALLOCATEP533OK);
    isotropic(&reference->A_tx, 0, 1); isotropic(&reference->A_rx, 0, 1);
    assert(read_var(reference, argv[1]) == RTN_READP1239OK);
    char directory[256]; assert(strlen(argv[1]) < sizeof(directory)); strcpy(directory, argv[1]);
    char filename[512]; snprintf(filename, sizeof(filename), "%sP1239-3 Decile Factors.txt", directory);
    FILE *file = fopen(filename, "rb"); assert(file && hf_variability_load(variability, file)); fclose(file);
    unsigned cases = 0, positive = 0;
    const double circuits[][4] = {{42.79,-83.63,40,-74}, {40,-100,50,10},
        {-33.9,151.2,40,-74}, {0,0,70,179}};
    const unsigned hours[] = {0,6,12,18};
    const double frequencies[] = {3.6,7.1,10.12,14.1,18.1,21.1,24.93,28.1};
    for (unsigned month = 0; month < 12; ++month) {
        reference->hf_iso_tx = month%2 ? 3.25 : 0;
        reference->hf_iso_rx = month%2 ? -1.75 : 0;
        for (unsigned a=0; a<360; ++a) for (unsigned e=0; e<=90; ++e) {
            reference->A_tx.pattern[0][a][e]=reference->hf_iso_tx;
            reference->A_rx.pattern[0][a][e]=reference->hf_iso_rx;
        }
        assert(read_maps(month, reference->foF2, reference->M3kF2, directory, 1) == RTN_READIONPARAOK);
        assert(read_noise(&reference->noiseP, directory, month) == RTN_READFAMDUDOK);
        snprintf(filename, sizeof(filename), "%sCOEFF%02uW.txt", directory, month+1);
        file = fopen(filename, "rb"); assert(file && hf_noise_data_load(noise, file, month+1)); fclose(file);
        snprintf(filename, sizeof(filename), "%sionos%02u.bin", directory, month+1);
        FILE *map_file = fopen(filename, "rb"); assert(map_file && hf_ionosphere_cache_bind(cache, map_file));
        for (unsigned circuit = 0; circuit < 4; ++circuit)
            for (unsigned h = 0; h < 4; ++h)
                for (unsigned f = 0; f < 8; ++f)
                    for (unsigned power = 0; power < 2; ++power)
                        for (unsigned ssn = 0; ssn < 2; ++ssn)
                            for (unsigned path_type = 0; path_type < 2; ++path_type)
                                for (unsigned modulation = 0; modulation < 2; ++modulation) {
                                    reference->year = 2026; reference->month = month; reference->hour = hours[h];
                                    reference->SSN = ssn ? 160 : 80; reference->SorL = path_type;
                                    reference->Modulation = modulation; reference->frequency = frequencies[f];
                                    reference->BW = modulation ? 500 : 3000; reference->txpower = power ? 0 : -10;
                                    reference->SNRr = modulation ? 0 : 20; reference->SNRXXp = 90;
                                    reference->SIRr = 10; reference->A = 10; reference->TW = 5; reference->FW = 50;
                                    reference->T0 = 1; reference->F0 = 1; reference->noiseP.ManMadeNoise = RESIDENTIAL;
                                    reference->L_tx.lat = circuits[circuit][0] * 0.0174532925;
                                    reference->L_tx.lng = circuits[circuit][1] * 0.0174532925;
                                    reference->L_rx.lat = circuits[circuit][2] * 0.0174532925;
                                    reference->L_rx.lng = circuits[circuit][3] * 0.0174532925;
                                    *port = *reference;
                                    port->hf_workspace = workspace;
                                    port->foF2 = NULL; port->M3kF2 = NULL; port->foF2var = NULL;
                                    port->A_tx.pattern = port->A_rx.pattern = NULL;
                                    port->hf_ionosphere = cache; port->hf_variability = variability;
                                    port->hf_isotropic = 1;
                                    assert(bind_noise(&port->noiseP, noise, view));
                                    assert(calculate_reference(reference) == RTN_P533OK);
                                    int status = calculate_port(port);
                                    if (status != RTN_P533OK) { fprintf(stderr, "Port error %d case %u month %u\n",status,cases,month+1); abort(); }
                                    compare(reference, port); ++cases;
                                    if (port->BCR > 0) ++positive;
                                }
        fclose(map_file); cache->file = NULL;
        printf("Month %02u: %u complete circuit comparisons passed.\n", month+1, cases); fflush(stdout);
    }
    assert(cases == 24576 && positive > 0);
    /* Additional complete circuits using compact Type 14 synthetic patterns. */
    free_antenna(&reference->A_tx); free_antenna(&reference->A_rx);
    hf_antenna_t *tx=calloc(1,sizeof(*tx)), *rx=calloc(1,sizeof(*rx)); assert(tx && rx);
    file=antenna_fixture(3.25);
    assert(read_antenna(&reference->A_tx,file,1)==RTN_READANTENNAPATTERNSOK && hf_antenna_load_type14(tx,file)); fclose(file);
    file=antenna_fixture(-1.75);
    assert(read_antenna(&reference->A_rx,file,1)==RTN_READANTENNAPATTERNSOK && hf_antenna_load_type14(rx,file)); fclose(file);
    assert(read_maps(9,reference->foF2,reference->M3kF2,directory,1)==RTN_READIONPARAOK);
    assert(read_noise(&reference->noiseP,directory,9)==RTN_READFAMDUDOK);
    snprintf(filename,sizeof(filename),"%sCOEFF10W.txt",directory);
    file=fopen(filename,"rb"); assert(file && hf_noise_data_load(noise,file,10)); fclose(file);
    snprintf(filename,sizeof(filename),"%sionos10.bin",directory);
    file=fopen(filename,"rb"); assert(file && hf_ionosphere_cache_bind(cache,file));
    unsigned compact_cases=0;
    for (unsigned circuit=0; circuit<4; ++circuit)
        for (unsigned h=0; h<4; ++h)
            for (unsigned f=0; f<8; ++f)
                for (unsigned path_type=0; path_type<2; ++path_type)
                    for (unsigned modulation=0; modulation<2; ++modulation) {
                        reference->month=9; reference->hour=hours[h]; reference->frequency=frequencies[f];
                        reference->SorL=path_type; reference->Modulation=modulation;
                        reference->BW=modulation ? 500 : 3000; reference->SNRr=modulation ? 0 : 20;
                        reference->txpower=-10; reference->SSN=80;
                        reference->L_tx.lat=circuits[circuit][0]*0.0174532925; reference->L_tx.lng=circuits[circuit][1]*0.0174532925;
                        reference->L_rx.lat=circuits[circuit][2]*0.0174532925; reference->L_rx.lng=circuits[circuit][3]*0.0174532925;
                        *port=*reference; port->foF2=NULL; port->M3kF2=NULL; port->foF2var=NULL;
                        port->A_tx.pattern=port->A_rx.pattern=NULL;
                        port->hf_ionosphere=cache; port->hf_variability=variability;
                        port->hf_workspace=workspace;
                        port->hf_isotropic=0; port->hf_tx=tx; port->hf_rx=rx;
                        assert(bind_noise(&port->noiseP,noise,view));
                        assert(calculate_reference(reference)==RTN_P533OK && calculate_port(port)==RTN_P533OK);
                        compare(reference,port); ++compact_cases;
                    }
    assert(compact_cases==512); fclose(file); cache->file=NULL;
    port->hf_workspace=NULL;
    assert(calculate_port(port)==HF_PORT_INPUT_ERROR && !port->hf_abort);
    port->hf_workspace=workspace;
    port->frequency = NAN; assert(calculate_port(port) == HF_PORT_INPUT_ERROR);
    port->frequency = 14.1;
    assert(calculate_port(port) == RTN_ERRNOFOF2DATA);
    assert(!bind_noise(&port->noiseP,NULL,view) && !port->noiseP.fakp && !port->noiseP.dud);
    assert(bind_noise(&port->noiseP,noise,view));
    /* Lost SD input must abort a circuit, not calculate with missing values. */
    FILE *missing = tmpfile(); assert(missing);
    const unsigned char head[5] = {0xFF,0xC0,0x6E,0x55,0x00};
    const unsigned char tail[5] = {0xC0,0x6E,0x55,0x00,0xFF};
    for (unsigned map = 0; map < 2; ++map) {
        long base = map * (5598912L+10);
        assert(fseek(missing,base,SEEK_SET)==0 && fwrite(head,1,5,missing)==5);
        assert(fseek(missing,base+5+5598912L,SEEK_SET)==0 && fwrite(tail,1,5,missing)==5);
    }
    assert(fflush(missing)==0 && hf_ionosphere_cache_bind(cache,missing));
    assert(ftruncate(fileno(missing),0)==0 && fseek(missing,0,SEEK_SET)==0);
    assert(calculate_port(port)==HF_PORT_DATA_ERROR && !port->hf_abort);
    fclose(missing);
    printf("HF circuits passed: %u isotropic cases (%u positive reliability), %u compact-antenna cases, %u output comparisons.\n",cases,positive,compact_cases,comparisons);
    assert(release(reference) == RTN_PATHFREED);
    free(reference); free(port); free(variability); free(noise); free(cache); free(view); free(tx); free(rx); free(workspace);
    dlclose(ported); dlclose(noise_library); dlclose(original);
}
