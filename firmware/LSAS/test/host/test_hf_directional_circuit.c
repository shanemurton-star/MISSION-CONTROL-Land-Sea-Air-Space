/* Development-only full-circuit comparison. Never a source of panel forecasts. */
#include "hf_port.h"
#include "hf_pilot_check.h"
#include "hf_directional_query.h"
#include "hf_request_bridge.h"
#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    hf_directional_pair_t pair;
    unsigned tx_calls,rx_calls,fail_after;
} query_t;
static bool gain(void *context,bool rx,double frequency,double bearing,double elevation,double *out)
{
    query_t *q=context;
    if(rx) q->rx_calls++; else q->tx_calls++;
    if(q->fail_after && q->tx_calls+q->rx_calls>=q->fail_after) return false;
    return hf_directional_pair_gain(&q->pair,rx,frequency,bearing,elevation,out);
}
static void release_antenna(struct Antenna *a)
{
    for(int f=0;f<a->freqn;f++) {
        for(unsigned b=0;b<360;b++) free(a->pattern[f][b]);
        free(a->pattern[f]);
    }
    free(a->pattern);free(a->freqs);memset(a,0,sizeof(*a));
}
static FILE *snapshot(const char *directory,const hf_asset_descriptor_t *descriptor,void **bytes)
{
    char name[1024];assert(snprintf(name,sizeof(name),"%s/%s",directory,descriptor->name)<(int)sizeof(name));
    FILE *source=fopen(name,"rb");assert(source);
    assert(!fseek(source,0,SEEK_END) && ftell(source)==descriptor->bytes);rewind(source);
    *bytes=malloc(descriptor->bytes);assert(*bytes);
    assert(fread(*bytes,1,descriptor->bytes,source)==descriptor->bytes);fclose(source);
    FILE *file=fmemopen(*bytes,descriptor->bytes,"rb");assert(file);
    hf_asset_verifier_t *check=calloc(1,sizeof(*check));assert(check);
    hf_asset_verifier_init(check);assert(hf_asset_verifier_begin_descriptor(check,descriptor));
    while(check->status==HF_ASSET_READING) hf_asset_verifier_step(check,file);
    assert(check->status==HF_ASSET_VERIFIED);free(check);rewind(file);return file;
}
static void index_pattern(hf_directional_antenna_t *a,FILE *file,unsigned rotation)
{
    assert(hf_directional_antenna_begin(a,file,rotation));
    for(unsigned b=0;b<360;b++) assert(hf_directional_antenna_step(a,file));
    assert(a->valid && a->frequency_mhz==14.1);
}
static unsigned comparisons;
static double max_difference;
static void compare(const struct PathData *reference,const struct PathData *port)
{
    /* Applying loss before reference interpolation vs after port interpolation
     * can change roundoff. Absolute 1e-8 in native units; no relative relaxation. */
#define SAME(field) do { \
    double delta=fabs(reference->field-port->field); \
    if(!isfinite(reference->field) || !isfinite(port->field) || delta>1e-8) { \
        fprintf(stderr,"Mismatch %s reference=%.17g port=%.17g month=%d hour=%d path=%d\n", \
            #field,reference->field,port->field,reference->month+1,reference->hour,reference->SorL);abort(); \
    } if(delta>max_difference) max_difference=delta;comparisons++; \
} while(0)
    SAME(distance);SAME(BMUF);SAME(MUF50);SAME(MUF90);SAME(MUF10);SAME(OPMUF);
    SAME(Pr);SAME(SNR);SAME(BCR);SAME(OCR);SAME(OCRs);SAME(Grw);
    SAME(noiseP.FaA);SAME(noiseP.DuA);SAME(noiseP.DlA);
    SAME(noiseP.FaM);SAME(noiseP.DuM);SAME(noiseP.DlM);
    SAME(noiseP.FaG);SAME(noiseP.DuG);SAME(noiseP.DlG);
    SAME(noiseP.FamT);SAME(noiseP.DuT);SAME(noiseP.DlT);
#undef SAME
}
int main(int argc,char **argv)
{
    assert(argc==4 || argc==5); /* Optional saved-input policy comparison. */
    bool saved_policy=argc==5 && !strcmp(argv[4],"saved");
    void *original=dlopen("libp533.so",RTLD_NOW|RTLD_LOCAL);
    void *noise_library=dlopen("libp372.so",RTLD_NOW|RTLD_LOCAL);
    void *ported=dlopen(argv[2],RTLD_NOW|RTLD_LOCAL);
    if(!original || !noise_library || !ported) { fprintf(stderr,"%s\n",dlerror());return 1; }
    int (*allocate)(struct PathData *)=dlsym(original,"AllocatePathMemory");
    int (*release)(struct PathData *)=dlsym(original,"FreePathMemory");
    int (*calculate)(struct PathData *)=dlsym(original,"P533");
    int (*path_size)(void)=dlsym(original,"sizeofPathDataStruct");
    int (*maps)(int,float ****,float ****,char *,int)=dlsym(original,"ReadIonParametersBin");
    int (*variation)(struct PathData *,const char *)=dlsym(original,"ReadP1239");
    int (*read_noise)(struct NoiseParams *,const char *,int)=dlsym(noise_library,"ReadFamDud");
    int (*read_antenna)(struct Antenna *,FILE *,double,int)=dlsym(original,"ReadType13");
    int (*calculate_port)(struct PathData *)=dlsym(ported,"hf_port_calculate");
    bool (*bind_noise)(struct NoiseParams *,hf_noise_data_t *,hf_port_noise_view_t *)=dlsym(ported,"hf_port_bind_noise");
    assert(allocate && release && calculate && path_size && maps && variation && read_noise && read_antenna && calculate_port && bind_noise);
    assert(offsetof(struct PathData,hf_ionosphere)==(unsigned)path_size());
    struct PathData *reference=calloc(1,sizeof(*reference)),*port=calloc(1,sizeof(*port));
    hf_variability_t *var=calloc(1,sizeof(*var));hf_noise_data_t *noise=calloc(1,sizeof(*noise));
    hf_ionosphere_cache_t *cache=calloc(1,sizeof(*cache));hf_port_noise_view_t *view=calloc(1,sizeof(*view));
    struct hf_port_workspace *workspace=calloc(1,sizeof(*workspace));
    assert(reference && port && var && noise && cache && view && workspace);
    assert(calculate(reference)==RTN_ERRYEAR);assert(allocate(reference)==RTN_ALLOCATEP533OK);
    assert(variation(reference,argv[1])==RTN_READP1239OK);
    char name[1024],directory[1024];assert(strlen(argv[1])<sizeof(directory));strcpy(directory,argv[1]);
    assert(snprintf(name,sizeof(name),"%sP1239-3 Decile Factors.txt",directory)<(int)sizeof(name));
    FILE *file=fopen(name,"rb");assert(file && hf_variability_load(var,file));fclose(file);
    hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=request.antenna_inputs.rx_ground=1;
    FILE *patterns[2];void *buffers[2];
    for(unsigned ground=0;ground<2;ground++) {
        request.antenna_inputs.tx_ground=ground+1;
        const hf_asset_descriptor_t *descriptor=hf_pilot_descriptor(&request,false);assert(descriptor);
        patterns[ground]=snapshot(argv[3],descriptor,&buffers[ground]);
    }
    const unsigned profiles[][6]={{0,0,0,0,0,0},{0,1,37,203,13,27},
        {1,0,359,91,200,0},{1,1,90,179,0,200}};
    const double circuits[][4]={{42.79,-83.63,40,-74},{40,-100,50,10},
        {-33.9,151.2,40,-74},{0,0,70,179}};
    const unsigned hours[]={0,6,12,18};
    unsigned cases=0,positive=0;query_t query={0};hf_directional_antenna_t tx,rx;
    double example_power[4]={0};
    for(unsigned month=0;month<12;month++) {
        assert(maps(month,reference->foF2,reference->M3kF2,directory,1)==RTN_READIONPARAOK);
        assert(read_noise(&reference->noiseP,directory,month)==RTN_READFAMDUDOK);
        assert(snprintf(name,sizeof(name),"%sCOEFF%02uW.txt",directory,month+1)<(int)sizeof(name));
        file=fopen(name,"rb");assert(file && hf_noise_data_load(noise,file,month+1));fclose(file);
        assert(snprintf(name,sizeof(name),"%sionos%02u.bin",directory,month+1)<(int)sizeof(name));
        FILE *map_file=fopen(name,"rb");assert(map_file && hf_ionosphere_cache_bind(cache,map_file));
        for(unsigned profile=0;profile<4;profile++) {
            const unsigned *p=profiles[profile];release_antenna(&reference->A_tx);release_antenna(&reference->A_rx);
            rewind(patterns[p[0]]);
            assert(read_antenna(&reference->A_tx,patterns[p[0]],(p[2]+.25)/57.2957795,1)==RTN_READANTENNAPATTERNSOK);
            rewind(patterns[p[1]]);
            assert(read_antenna(&reference->A_rx,patterns[p[1]],(p[3]+.25)/57.2957795,1)==RTN_READANTENNAPATTERNSOK);
            for(unsigned b=0;b<360;b++) for(unsigned e=0;e<=90;e++) {
                reference->A_tx.pattern[0][b][e]-=p[4]/10.0;
                reference->A_rx.pattern[0][b][e]-=p[5]/10.0;
            }
            index_pattern(&tx,patterns[p[0]],p[2]);index_pattern(&rx,patterns[p[1]],p[3]);
            query.pair=(hf_directional_pair_t){&tx,&rx,patterns[p[0]],patterns[p[1]],p[4],p[5]};
            for(unsigned c=0;c<4;c++) for(unsigned h=0;h<4;h++)
                for(unsigned path=0;path<2;path++) for(unsigned mode=0;mode<2;mode++) {
                    reference->year=2026;reference->month=month;reference->hour=hours[h];
                    reference->SSN=profile%2?160:80;reference->SorL=path;reference->Modulation=mode;
                    reference->frequency=14.1;reference->BW=mode?500:3000;reference->txpower=profile%2?0:-10;
                    reference->SNRr=mode?0:20;reference->SNRXXp=90;reference->SIRr=10;reference->A=10;
                    reference->TW=5;reference->FW=50;reference->T0=1;reference->F0=1;
                    reference->noiseP.ManMadeNoise=RESIDENTIAL;
                    reference->L_tx.lat=circuits[c][0]*0.0174532925;reference->L_tx.lng=circuits[c][1]*0.0174532925;
                    reference->L_rx.lat=circuits[c][2]*0.0174532925;reference->L_rx.lng=circuits[c][3]*0.0174532925;
                    hf_request_t saved={0};
                    if(saved_policy) {
                        voacap_settings_defaults(&saved.settings);strcpy(saved.settings.grid,"JO00aa");
                        saved.settings.watts=profile%2?1000:100;saved.settings.mode=mode;saved.settings.path=path;
                        saved.year=2026;saved.month=month+1;saved.hour=hours[h];saved.band=3;
                        saved.frequency_mhz=14.1;saved.tx_power_dbkw=profile%2?0:-10;
                        saved.tx_latitude=circuits[c][0];saved.tx_longitude=circuits[c][1];
                        saved.rx_latitude=circuits[c][2];saved.rx_longitude=circuits[c][3];
                        hf_model_settings_defaults(&saved.environment);saved.environment.configured=1;
                        saved.environment.ssn=profile%2?160:80;saved.environment.noise=c;
                        hf_antenna_settings_defaults(&saved.antenna_inputs);saved.antenna_inputs.configured=1;
                        saved.antenna_inputs.tx_ground=p[0]+1;saved.antenna_inputs.rx_ground=p[1]+1;
                        saved.antenna_inputs.tx_broadside=p[2];saved.antenna_inputs.rx_broadside=p[3];
                        saved.antenna_inputs.tx_loss_tenths=p[4];saved.antenna_inputs.rx_loss_tenths=p[5];
                        /* Independent native mapping; never call the bridge for reference. */
                        reference->Modulation=ANALOG;reference->noiseP.ManMadeNoise=c;
                        reference->SNRr=(mode?19.0:38.0)-10*log10(mode?500.0:3000.0);
                        reference->SIRr=reference->A=reference->TW=reference->FW=reference->T0=reference->F0=0;
                    }
                    *port=*reference;port->foF2=port->M3kF2=NULL;port->foF2var=NULL;
                    if(saved_policy) assert(hf_request_bind_path(&saved,port));
                    port->A_tx.pattern=port->A_rx.pattern=NULL;port->hf_workspace=workspace;
                    port->hf_ionosphere=cache;port->hf_variability=var;port->hf_isotropic=0;
                    port->hf_gain=gain;port->hf_gain_context=&query;
                    assert(bind_noise(&port->noiseP,noise,view));
                    assert(calculate(reference)==RTN_P533OK && calculate_port(port)==RTN_P533OK);
                    compare(reference,port);cases++;if(port->BCR>0) positive++;
                    if(!month && !c && !h && !path && !mode) example_power[profile]=port->Pr;
                }
        }
        fclose(map_file);cache->file=NULL;
        printf("Directional month %02u: %u circuits passed.\n",month+1,cases);fflush(stdout);
    }
    assert(cases==3072 && comparisons==cases*24 && positive && query.tx_calls && query.rx_calls);
    assert(example_power[0]!=example_power[1] && example_power[2]!=example_power[3]);
    /* Keep all owners alive while inducing failure; every restart is explicit. */
    assert(snprintf(name,sizeof(name),"%sionos12.bin",directory)<(int)sizeof(name));
    file=fopen(name,"rb");assert(file && hf_ionosphere_cache_bind(cache,file));
    port->frequency=14.2;assert(calculate_port(port)==HF_PORT_DATA_ERROR && !port->hf_abort);
    port->frequency=14.1;query.tx_calls=query.rx_calls=0;query.fail_after=3;
    assert(calculate_port(port)==HF_PORT_DATA_ERROR && !port->hf_abort);query.fail_after=0;
    assert(calculate_port(port)==RTN_P533OK);compare(reference,port);
    FILE *saved=query.pair.rx_file;query.pair.rx_file=NULL;
    assert(calculate_port(port)==HF_PORT_DATA_ERROR && !port->hf_abort);query.pair.rx_file=saved;
    assert(calculate_port(port)==RTN_P533OK);compare(reference,port);
    uint16_t loss=query.pair.tx_loss_tenths;query.pair.tx_loss_tenths=201;
    assert(calculate_port(port)==HF_PORT_DATA_ERROR && !port->hf_abort);query.pair.tx_loss_tenths=loss;
    assert(calculate_port(port)==RTN_P533OK);compare(reference,port);fclose(file);
    printf("Physical directional circuits: %u cases / %u comparisons / %u positive BCR; max absolute difference %.3g.\n",cases,comparisons,positive,max_difference);
    printf("Wrong frequency, interrupted query, missing RX, invalid loss and restart passed; forecasts remain disabled.\n");
    for(unsigned i=0;i<2;i++) { fclose(patterns[i]);free(buffers[i]); }
    assert(release(reference)==RTN_PATHFREED);
    free(reference);free(port);free(var);free(noise);free(cache);free(view);free(workspace);
    dlclose(ported);dlclose(noise_library);dlclose(original);
}
