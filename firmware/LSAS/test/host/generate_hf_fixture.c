/* Generates a bounded diagnostic artifact, NOT a user prediction asset.
 * Build with -include hf_fixture_trace.h to trace actual cache block reads. */
#include <stdio.h>
#undef fread
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <dlfcn.h>
#include "hf_port.h"
#include "hf_fixture.h"
#include "hf_pilot_check.h"
#include "hf_directional_snapshot.h"
#include "hf_directional_query.h"
#include <math.h>

typedef struct { uint32_t offset; unsigned char bytes[96]; } record_t;
static record_t records[4096];
static unsigned record_count;
static FILE *traced_file;
size_t hf_fixture_trace_read(void *data, size_t size, size_t count, FILE *file)
{
    long offset=ftell(file);
    size_t result=fread(data,size,count,file);
    if (file==traced_file && size*count==96 && result==count) {
        unsigned i;
        for(i=0;i<record_count;i++) if(records[i].offset==(uint32_t)offset) break;
        if(i==record_count) {
            assert(record_count<4096 && offset>=0);
            records[i].offset=(uint32_t)offset;
            memcpy(records[i].bytes,data,96); ++record_count;
        }
    }
    return result;
}
static int ordered(const void *a,const void *b)
{
    uint32_t x=((const record_t *)a)->offset,y=((const record_t *)b)->offset;
    return x<y ? -1 : x>y;
}
static void put32(FILE *file,uint32_t x)
{
    unsigned char b[4]={x,x>>8,x>>16,x>>24}; assert(fwrite(b,1,4,file)==4);
}
static void put_double(FILE *file,double value)
{
    uint64_t bits; memcpy(&bits,&value,8);
    for(unsigned i=0;i<8;i++) assert(fputc((bits>>(8*i))&255,file)!=EOF);
}
static void put_doubles(FILE *file,const double *values,unsigned count)
{ for(unsigned i=0;i<count;i++) put_double(file,values[i]); }

int main(int argc,char **argv)
{
    assert(argc==3 || argc==4); /* optional pilot directory selects fixed directional cases */
    bool directional=argc==4;
    void *library=dlopen("libp533.so",RTLD_NOW|RTLD_LOCAL);
    void *noise_library=dlopen("libp372.so",RTLD_NOW|RTLD_LOCAL);
    assert(library && noise_library);
    int (*allocate)(struct PathData *)=dlsym(library,"AllocatePathMemory");
    int (*release)(struct PathData *)=dlsym(library,"FreePathMemory");
    int (*calculate)(struct PathData *)=dlsym(library,"P533");
    int (*maps)(int,float ****,float ****,char *,int)=dlsym(library,"ReadIonParametersBin");
    int (*variation)(struct PathData *,const char *)=dlsym(library,"ReadP1239");
    int (*noise_reader)(struct NoiseParams *,const char *,int)=dlsym(noise_library,"ReadFamDud");
    void (*isotropic)(struct Antenna *,double,int)=dlsym(library,"IsotropicPattern");
    int (*read_antenna)(struct Antenna *,FILE *,double,int)=dlsym(library,"ReadType13");
    assert(allocate && release && calculate && maps && variation && noise_reader && isotropic);
    struct PathData *reference=calloc(1,sizeof(*reference)),*port=calloc(1,sizeof(*port));
    hf_noise_data_t *noise=calloc(1,sizeof(*noise));
    hf_variability_t *var=calloc(1,sizeof(*var));
    hf_ionosphere_cache_t *cache=calloc(1,sizeof(*cache));
    hf_port_noise_view_t *view=calloc(1,sizeof(*view));
    struct hf_port_workspace *workspace=calloc(1,sizeof(*workspace));
    assert(reference && port && noise && var && cache && view && workspace);
    assert(calculate(reference)==RTN_ERRYEAR && allocate(reference)==RTN_ALLOCATEP533OK);
    hf_directional_snapshot_t *snapshots=calloc(2,sizeof(*snapshots));void *buffers[2]={0};
    hf_directional_pair_t pair={0};assert(snapshots);
    if(directional) {
        assert(read_antenna);
        hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
        hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
        request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
        const unsigned rotations[]={HF_FIXTURE_TX_ROTATION,HF_FIXTURE_RX_ROTATION};
        const unsigned losses[]={HF_FIXTURE_TX_LOSS,HF_FIXTURE_RX_LOSS};
        for(unsigned rx=0;rx<2;rx++) {
            const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,rx!=0);assert(asset);
            char name[1024];assert(snprintf(name,sizeof(name),"%s/%s",argv[3],asset->name)<(int)sizeof(name));
            FILE *input=fopen(name,"rb");assert(input && !fseek(input,0,SEEK_END) && ftell(input)==asset->bytes);rewind(input);
            buffers[rx]=malloc(asset->bytes);assert(buffers[rx] && fread(buffers[rx],1,asset->bytes,input)==asset->bytes);fclose(input);
            assert(hf_directional_snapshot_open(&snapshots[rx],buffers[rx],asset->bytes,asset,rotations[rx],NULL,NULL)==HF_SNAPSHOT_OK);
            struct Antenna *antenna=rx?&reference->A_rx:&reference->A_tx;
            rewind(snapshots[rx].stream);
            assert(read_antenna(antenna,snapshots[rx].stream,(rotations[rx]+.25)/57.2957795,1)==RTN_READANTENNAPATTERNSOK);
            for(unsigned a=0;a<360;a++) for(unsigned e=0;e<=90;e++) antenna->pattern[0][a][e]-=losses[rx]/10.0;
        }
        pair=(hf_directional_pair_t){&snapshots[0].antenna,&snapshots[1].antenna,
            snapshots[0].stream,snapshots[1].stream,HF_FIXTURE_TX_LOSS,HF_FIXTURE_RX_LOSS};
    } else { isotropic(&reference->A_tx,0,1);isotropic(&reference->A_rx,0,1); }
    char directory[256],filename[512]; assert(strlen(argv[1])<sizeof(directory)); strcpy(directory,argv[1]);
    assert(maps(9,reference->foF2,reference->M3kF2,directory,1)==RTN_READIONPARAOK);
    assert(variation(reference,directory)==RTN_READP1239OK);
    assert(noise_reader(&reference->noiseP,directory,9)==RTN_READFAMDUDOK);
    snprintf(filename,sizeof(filename),"%sCOEFF10W.txt",directory);
    FILE *file=fopen(filename,"rb"); assert(file && hf_noise_data_load(noise,file,10)); fclose(file);
    snprintf(filename,sizeof(filename),"%sP1239-3 Decile Factors.txt",directory);
    file=fopen(filename,"rb"); assert(file && hf_variability_load(var,file)); fclose(file);
    snprintf(filename,sizeof(filename),"%sionos10.bin",directory);
    traced_file=fopen(filename,"rb"); assert(traced_file && hf_ionosphere_cache_bind(cache,traced_file));
    double samples[8][11];
    unsigned sample=0;
    for(unsigned circuit=0;circuit<2;circuit++) for(unsigned direction=0;direction<2;direction++) for(unsigned band=0;band<2;band++) {
        reference->year=2026; reference->month=9; reference->hour=band?12:6;
        reference->SSN=80; reference->SorL=direction; reference->Modulation=ANALOG;
        reference->frequency=directional?14.1:band?14.1:7.1; reference->BW=3000; reference->txpower=-10;
        reference->SNRr=20; reference->SNRXXp=90; reference->SIRr=10;
        reference->A=10; reference->TW=5; reference->FW=50; reference->T0=1; reference->F0=1;
        reference->noiseP.ManMadeNoise=RESIDENTIAL;
        reference->L_tx.lat=42.79*0.0174532925; reference->L_tx.lng=-83.63*0.0174532925;
        reference->L_rx.lat=(circuit?50:40)*0.0174532925;
        reference->L_rx.lng=(circuit?10:-74)*0.0174532925;
        *port=*reference; port->foF2=NULL; port->M3kF2=NULL; port->foF2var=NULL;
        port->hf_ionosphere=cache; port->hf_variability=var; port->hf_workspace=workspace;
        port->hf_isotropic=directional?0:1; port->A_tx.pattern=port->A_rx.pattern=NULL;
        port->hf_gain=directional?hf_directional_pair_gain:NULL;port->hf_gain_context=directional?&pair:NULL;
        assert(hf_port_bind_noise(&port->noiseP,noise,view));
        assert(calculate(reference)==RTN_P533OK && hf_port_calculate(port)==RTN_P533OK);
        double values[]={reference->distance,reference->BMUF,reference->Pr,reference->SNR,reference->BCR,reference->OCR,reference->OCRs};
        double actual[]={port->distance,port->BMUF,port->Pr,port->SNR,port->BCR,port->OCR,port->OCRs};
        if(directional) { for(unsigned i=0;i<7;i++) assert(isfinite(actual[i]) && fabs(values[i]-actual[i])<=1e-8); }
        else assert(!memcmp(values,actual,sizeof(values)));
        samples[sample][0]=reference->L_rx.lat; samples[sample][1]=reference->L_rx.lng;
        samples[sample][2]=reference->frequency; samples[sample][3]=reference->hour+24*direction;
        memcpy(samples[sample]+4,values,sizeof(values)); ++sample;
    }
    qsort(records,record_count,sizeof(*records),ordered);
    FILE *output=fopen(argv[2],"wb"); assert(output);
    assert(fwrite(directional?"HFP4DX01":"HFP4FX01",1,8,output)==8); put32(output,record_count); put32(output,sample);
    put_doubles(output,noise->fakp,2784); put_doubles(output,noise->fakabp,12);
    put_doubles(output,noise->dud,300); put_doubles(output,noise->fam,168);
    put_doubles(output,var->values,HF_VARIABILITY_VALUES);
    for(unsigned i=0;i<sample;i++) put_doubles(output,samples[i],11);
    for(unsigned i=0;i<record_count;i++) { put32(output,records[i].offset); assert(fwrite(records[i].bytes,1,96,output)==96); }
    assert(fclose(output)==0);
    printf("Fixture: directional=%d, %u reference cases, %u map blocks, %u bytes.\n",directional,sample,record_count,16+26112+65664+sample*88+record_count*100);
    fclose(traced_file); assert(release(reference)==RTN_PATHFREED);
    free(reference); free(port); free(noise); free(var); free(cache); free(view); free(workspace);
    for(unsigned i=0;i<2;i++) { hf_directional_snapshot_close(&snapshots[i]);free(buffers[i]); }free(snapshots);
    dlclose(library); dlclose(noise_library);
}
