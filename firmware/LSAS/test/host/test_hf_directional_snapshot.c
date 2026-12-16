#include "hf_directional_snapshot.h"
#include "hf_directional_query.h"
#include "hf_pilot_check.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static unsigned steps,stop_at;
static bool checkpoint(void *unused) { (void)unused;return ++steps<stop_at; }
int main(int argc,char **argv)
{
    assert(argc==2);hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    hf_directional_snapshot_t *s=calloc(2,sizeof(*s));assert(s);void *buffers[2];
    for(unsigned rx=0;rx<2;rx++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,rx!=0);assert(asset);
        char name[1024];snprintf(name,sizeof(name),"%s/%s",argv[1],asset->name);
        FILE *file=fopen(name,"rb");assert(file);buffers[rx]=malloc(asset->bytes+1);
        assert(buffers[rx] && fread(buffers[rx],1,asset->bytes,file)==asset->bytes);fclose(file);
        ((char *)buffers[rx])[asset->bytes]='\0';
        steps=0;stop_at=10000;
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,rx?203:37,checkpoint,NULL)==HF_SNAPSHOT_OK);
        unsigned complete_steps=steps;FILE *owned=s[rx].stream;
        assert(owned && s[rx].antenna.valid);
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,0,NULL,NULL)==HF_SNAPSHOT_INVALID && s[rx].stream==owned);
        hf_directional_snapshot_close(&s[rx]);hf_directional_snapshot_close(&s[rx]);assert(!s[rx].stream && !s[rx].antenna.valid);
        const unsigned stops[]={1,30,100,complete_steps};
        for(unsigned i=0;i<4;i++) {
            steps=0;stop_at=stops[i];
            assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,0,checkpoint,NULL)==HF_SNAPSHOT_INTERRUPTED);
            assert(!s[rx].stream && !s[rx].antenna.valid);
        }
        ((char *)buffers[rx])[0]^=1;
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,0,NULL,NULL)==HF_SNAPSHOT_CORRUPT && !s[rx].stream);
        ((char *)buffers[rx])[0]^=1;
        /* A matching hash is not sufficient: malformed type must reject. */
        char *type=strstr(buffers[rx],"13 antenna type");assert(type);type[1]='4';
        hf_asset_descriptor_t malformed=*asset;
        assert(CC_SHA256(buffers[rx],asset->bytes,malformed.sha256));
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,&malformed,0,NULL,NULL)==HF_SNAPSHOT_FORMAT);
        assert(!s[rx].stream && !s[rx].antenna.valid);type[1]='3';
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes-1,asset,0,NULL,NULL)==HF_SNAPSHOT_INVALID);
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,360,NULL,NULL)==HF_SNAPSHOT_INVALID);
        assert(hf_directional_snapshot_open(&s[rx],buffers[rx],asset->bytes,asset,rx?203:37,NULL,NULL)==HF_SNAPSHOT_OK);
    }
    hf_directional_pair_t pair={&s[0].antenna,&s[1].antenna,s[0].stream,s[1].stream,13,27};
    unsigned queries=0;
    for(unsigned b=0;b<360;b+=11) for(unsigned e=0;e<=90;e+=3) {
        double tx,rx;assert(hf_directional_pair_gain(&pair,false,14.1,b+.25,e,&tx));
        assert(hf_directional_pair_gain(&pair,true,14.1,b+.25,e,&rx));queries+=2;
    }
    hf_directional_snapshot_close(&s[0]);pair.tx_file=NULL;
    double value=123;assert(!hf_directional_pair_gain(&pair,false,14.1,45,30,&value) && value==123);
    assert(hf_directional_pair_gain(&pair,true,14.1,45,30,&value));
    hf_directional_snapshot_close(&s[1]);free(buffers[0]);free(buffers[1]);free(s);
    assert(hf_directional_snapshot_open(NULL,NULL,0,NULL,0,NULL,NULL)==HF_SNAPSHOT_INVALID);
    puts("Verified directional snapshots: paired ownership, independent queries, hash/size/rotation rejection, cancellation, explicit close/restart passed.");
    printf("Queries: %u.\n",queries);
}
