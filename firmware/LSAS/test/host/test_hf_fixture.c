#include <assert.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "hf_fixture.h"
static unsigned yields;
static void count_yield(void *context) { ++*(unsigned *)context; }
typedef struct { unsigned tx,rx; bool fail,nan; } gain_test_t;
/* Synthetic fixture routing test only, NOT a physical antenna or prediction. */
static bool fixture_gain(void *context,bool rx,double frequency,double bearing,double elevation,double *gain)
{
    gain_test_t *test=context;
    assert(frequency>=1.6 && isfinite(bearing) && isfinite(elevation));
    if(rx) test->rx++;else test->tx++;
    if(test->fail) return false;
    *gain=test->nan?NAN:0;return true;
}
int main(int argc,char **argv)
{
    assert(argc==2); FILE *input=fopen(argv[1],"rb"); assert(input);
    assert(!fseek(input,0,SEEK_END)); long size=ftell(input); rewind(input); assert(size>0);
    unsigned char *data=malloc(size); assert(data && fread(data,1,size,input)==(size_t)size); fclose(input);
    hf_noise_data_t *noise=calloc(1,sizeof(*noise)); hf_variability_t *var=calloc(1,sizeof(*var));
    struct hf_port_workspace *workspace=calloc(1,sizeof(*workspace));
    struct PathData *path=calloc(1,sizeof(*path)); hf_ionosphere_cache_t *cache=calloc(1,sizeof(*cache));
    hf_port_noise_view_t view; hf_fixture_t fixture;
    assert(noise && var && workspace && path && cache);
    FILE *file=hf_fixture_open(&fixture,data,size,noise,var); assert(file);
    assert(hf_ionosphere_cache_bind(cache,file));
    path->hf_workspace=workspace; path->hf_variability=var; path->hf_ionosphere=cache;
    path->hf_yield=count_yield; path->hf_yield_context=&yields;
    assert(hf_port_bind_noise(&path->noiseP,noise,&view));
    unsigned magnetic_hits=0, magnetic_misses=0;
    gain_test_t gain_test={0};unsigned hook_cases=0;
    uint64_t baseline_hits=0,baseline_loads=0;
    for(unsigned i=0;i<8;i++) {
        double expected[7]; assert(hf_fixture_case(&fixture,i,path,expected));
        path->hf_gain=NULL;path->hf_gain_context=NULL;
        unsigned before=yields;
        uint64_t hits_before=cache->hits,loads_before=cache->loads;
        assert(hf_port_calculate(path)==RTN_P533OK);
        double actual[]={path->distance,path->BMUF,path->Pr,path->SNR,path->BCR,path->OCR,path->OCRs};
        assert(!memcmp(expected,actual,sizeof(actual)));
        assert(workspace->magnetic_count <= HF_PORT_MAG_CACHE);
        assert(workspace->magnetic_next < HF_PORT_MAG_CACHE);
        assert(workspace->magnetic_hits + workspace->magnetic_misses == yields-before);
        for(unsigned j=0;j<workspace->magnetic_count;j++) {
            struct ControlPt fresh={0};
            fresh.L=workspace->magnetic[j].location;
            magfit(&fresh,100.0); magfit(&fresh,300.0);
            assert(!memcmp(fresh.dip,workspace->magnetic[j].dip,sizeof(fresh.dip)));
            assert(!memcmp(fresh.fH,workspace->magnetic[j].fH,sizeof(fresh.fH)));
        }
        magnetic_hits += workspace->magnetic_hits;
        magnetic_misses += workspace->magnetic_misses;
        baseline_hits+=cache->hits-hits_before;baseline_loads+=cache->loads-loads_before;
        path->hf_isotropic=0;path->hf_gain=fixture_gain;path->hf_gain_context=&gain_test;
        assert(hf_port_calculate(path)==RTN_P533OK);
        double via_hook[]={path->distance,path->BMUF,path->Pr,path->SNR,path->BCR,path->OCR,path->OCRs};
        assert(!memcmp(expected,via_hook,sizeof(via_hook)));hook_cases++;
    }
    assert(hook_cases==8 && gain_test.tx && gain_test.rx);
    gain_test.fail=true;assert(hf_port_calculate(path)==HF_PORT_DATA_ERROR && !path->hf_abort);
    gain_test.fail=false;gain_test.nan=true;assert(hf_port_calculate(path)==HF_PORT_DATA_ERROR && !path->hf_abort);
    gain_test.nan=false;path->hf_isotropic=1;assert(hf_port_calculate(path)==HF_PORT_INPUT_ERROR);
    path->hf_isotropic=0;assert(hf_port_calculate(path)==RTN_P533OK);
    assert(yields>0 && !hf_fixture_case(&fixture,8,path,(double[7]){0}));
    assert(magnetic_hits > magnetic_misses);
    /* Previously 45,566 loads/770 hits; reordered independent cells should
     * retain all-hour neighborhoods without changing the cache allocation. */
    assert(baseline_loads < 5000 && baseline_hits > 40000);
    printf("Ionosphere cache: %llu hits / %llu loads.\n",
           (unsigned long long)cache->hits,(unsigned long long)cache->loads);
    /* A valid but absent map block must fail, not silently return zeroes. */
    float hours[24]; assert(!hf_ionosphere_read_block(file,0,0,0,0,hours)); fclose(file);
    assert(!hf_fixture_open(&fixture,data,size-1,noise,var) && !noise->valid && !var->valid);
    data[0]^=1; assert(!hf_fixture_open(&fixture,data,size,noise,var)); data[0]^=1;
    printf("HF embedded fixture: 8 cases/56 exact reference values, %u yield hooks, missing data and malformed input passed.\n",yields);
    printf("Magnetic reuse: %u hits / %u calculations.\n",magnetic_hits,magnetic_misses);
    printf("Directional engine hook: %u exact fixture circuits, TX/RX dispatch, failure/nonfinite abort and restart passed.\n",hook_cases);
    free(data); free(noise); free(var); free(workspace); free(path); free(cache);
}
