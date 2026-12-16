#include "hf_fixture.h"
#include "hf_pilot_check.h"
#include "hf_directional_snapshot.h"
#include "hf_directional_query.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct { struct PathData *path;unsigned yields,stop; } checkpoint_t;
static void checkpoint(void *context)
{
    checkpoint_t *c=context;
    if(++c->yields==c->stop) longjmp(*c->path->hf_abort,1);
}
static void compare(struct PathData *path,const double expected[7])
{
    const double actual[]={path->distance,path->BMUF,path->Pr,path->SNR,path->BCR,path->OCR,path->OCRs};
    for(unsigned i=0;i<7;i++) if(!isfinite(actual[i]) || fabs(actual[i]-expected[i])>1e-8) {
        fprintf(stderr,"Field %u expected %.17g actual %.17g hour %d path %d\n",i,expected[i],actual[i],path->hour,path->SorL);abort();
    }
}
int main(int argc,char **argv)
{
    assert(argc==3);FILE *file=fopen(argv[1],"rb");assert(file && !fseek(file,0,SEEK_END));
    long bytes=ftell(file);assert(bytes>0);rewind(file);void *data=malloc(bytes);
    assert(data && fread(data,1,bytes,file)==(size_t)bytes);fclose(file);
    struct PathData *path=calloc(1,sizeof(*path));struct hf_port_workspace *workspace=calloc(1,sizeof(*workspace));
    hf_noise_data_t *noise=calloc(1,sizeof(*noise));hf_variability_t *var=calloc(1,sizeof(*var));
    hf_ionosphere_cache_t *cache=calloc(1,sizeof(*cache));hf_directional_snapshot_t *s=calloc(2,sizeof(*s));
    assert(path && workspace && noise && var && cache && s);
    hf_fixture_t fixture;file=hf_fixture_open(&fixture,data,bytes,noise,var);assert(file && fixture.directional);
    assert(hf_ionosphere_cache_bind(cache,file));hf_port_noise_view_t view;
    assert(hf_port_bind_noise(&path->noiseP,noise,&view));
    path->hf_workspace=workspace;path->hf_ionosphere=cache;path->hf_variability=var;
    checkpoint_t c={.path=path};path->hf_yield=checkpoint;path->hf_yield_context=&c;
    hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    void *buffers[2];
    for(unsigned rx=0;rx<2;rx++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,rx!=0);assert(asset);
        char name[1024];snprintf(name,sizeof(name),"%s/%s",argv[2],asset->name);
        FILE *input=fopen(name,"rb");assert(input);buffers[rx]=malloc(asset->bytes);
        assert(buffers[rx] && fread(buffers[rx],1,asset->bytes,input)==asset->bytes);fclose(input);
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,
            rx?HF_FIXTURE_RX_ROTATION:HF_FIXTURE_TX_ROTATION,NULL,NULL)==HF_SNAPSHOT_OK);
    }
    hf_directional_pair_t pair={&s[0].antenna,&s[1].antenna,s[0].stream,s[1].stream,HF_FIXTURE_TX_LOSS,HF_FIXTURE_RX_LOSS};
    path->hf_gain=hf_directional_pair_gain;path->hf_gain_context=&pair;
    double expected[7];
    for(unsigned i=0;i<8;i++) {
        assert(hf_fixture_case(&fixture,i,path,expected) && !path->hf_isotropic && path->frequency==14.1);
        assert(hf_port_calculate(path)==RTN_P533OK);compare(path,expected);
    }
    int requested_hour=path->hour;
    const unsigned stops[]={1,32,128};
    for(unsigned i=0;i<3;i++) {
        c.yields=0;c.stop=stops[i];
        assert(hf_port_calculate(path)==HF_PORT_DATA_ERROR && !path->hf_abort && path->hour==requested_hour);
        c.stop=0;assert(hf_port_calculate(path)==RTN_P533OK);compare(path,expected);
    }
    FILE *rx=pair.rx_file;pair.rx_file=NULL;
    assert(hf_port_calculate(path)==HF_PORT_DATA_ERROR && !path->hf_abort);
    pair.rx_file=rx;assert(hf_port_calculate(path)==RTN_P533OK);compare(path,expected);
    path->frequency=7.1;assert(hf_port_calculate(path)==HF_PORT_DATA_ERROR && !path->hf_abort);
    path->frequency=14.1;assert(hf_port_calculate(path)==RTN_P533OK);compare(path,expected);
    float hours[24];assert(!hf_ionosphere_read_block(file,0,0,0,0,hours));fclose(file);
    assert(!hf_fixture_open(&fixture,data,bytes-1,noise,var));
    ((char *)data)[0]^=1;assert(!hf_fixture_open(&fixture,data,bytes,noise,var));
    for(unsigned i=0;i<2;i++) { hf_directional_snapshot_close(&s[i]);free(buffers[i]); }
    free(s);free(path);free(workspace);free(noise);free(var);free(cache);free(data);
    puts("Directional embedded fixture: 8 circuits/56 reference values, cancellation/missing RX/wrong frequency/restart and absent-data rejection passed.");
}
