#include "hf_coeff_snapshot.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
typedef struct { unsigned calls,stop; } cancel_t;
static bool checkpoint(void *context) { cancel_t *c=context;return ++c->calls!=c->stop; }
int main(int argc,char **argv)
{
    assert(argc==2);
    hf_coeff_snapshot_t *s=calloc(1,sizeof(*s));assert(s);
    for(unsigned month=1;month<=12;month++) {
        unsigned ids[]={(month-1)*2,(month-1)*2+1,HF_ASSET_COUNT-1},chunks=0;
        void *buffers[3];size_t sizes[3];
        for(unsigned i=0;i<3;i++) {
            const hf_asset_descriptor_t *a=hf_asset_descriptor(ids[i]);sizes[i]=a->bytes;
            chunks+=(a->bytes+4095)/4096;
            char name[1024];snprintf(name,sizeof(name),"%s/%s",argv[1],a->name);
            FILE *f=fopen(name,"rb");assert(f);buffers[i]=malloc(sizes[i]);assert(buffers[i]);
            assert(fread(buffers[i],1,sizes[i],f)==sizes[i]);fclose(f);
        }
        assert(hf_coeff_snapshot_open(s,month,buffers,sizes,NULL,NULL)==HF_COEFF_OK);
        assert(s->valid && s->month==month && s->verified==3);
        FILE *owner=s->streams[0];hf_ionosphere_parameters_t p;
        assert(hf_ionosphere_parameters(&s->map,0,0,12,80,&p));assert(p.fo_f2>0 && p.m3000_f2>0);
        assert(hf_coeff_snapshot_open(s,month,buffers,sizes,NULL,NULL)==HF_COEFF_INVALID && s->streams[0]==owner && s->valid);
        hf_noise_data_t *noise=calloc(1,sizeof(*noise));hf_variability_t *variation=calloc(1,sizeof(*variation));assert(noise && variation);
        assert(hf_noise_data_load(noise,s->streams[1],month) && !memcmp(noise,&s->noise,sizeof(*noise)));
        assert(hf_variability_load(variation,s->streams[2]) && !memcmp(variation,&s->variation,sizeof(*variation)));
        free(noise);free(variation);hf_coeff_snapshot_close(s);hf_coeff_snapshot_close(s);
        assert(!s->valid && !s->map.file && !s->noise.valid && !s->variation.valid);
        for(unsigned i=0;i<3;i++) {
            ((unsigned char *)buffers[i])[0]^=1;
            assert(hf_coeff_snapshot_open(s,month,buffers,sizes,NULL,NULL)==HF_COEFF_CORRUPT && !s->valid && !s->streams[0]);
            ((unsigned char *)buffers[i])[0]^=1;
        }
        unsigned stops[]={1,chunks+1,chunks+1565,chunks+2218,chunks+2217+342+1};
        for(unsigned i=0;i<5;i++) {
            cancel_t c={.stop=stops[i]};
            assert(hf_coeff_snapshot_open(s,month,buffers,sizes,checkpoint,&c)==HF_COEFF_INTERRUPTED);
            assert(!s->valid && !s->streams[0] && !s->streams[1] && !s->streams[2] && !s->noise.valid && !s->variation.valid);
        }
        sizes[0]--;assert(hf_coeff_snapshot_open(s,month,buffers,sizes,NULL,NULL)==HF_COEFF_INVALID);sizes[0]++;
        assert(hf_coeff_snapshot_open(s,month,buffers,sizes,NULL,NULL)==HF_COEFF_OK);hf_coeff_snapshot_close(s);
        for(unsigned i=0;i<3;i++) free(buffers[i]);
    }
    assert(hf_coeff_snapshot_open(s,0,NULL,NULL,NULL,NULL)==HF_COEFF_INVALID);
    assert(hf_coeff_snapshot_open(s,13,NULL,NULL,NULL,NULL)==HF_COEFF_INVALID);free(s);
    puts("Monthly owners: all12 months, same-byte verification/read, legacy-reader agreement, corruption, hash/noise/variation cancellation, rejection/close/restart passed.");
}
