#include "hf_coeff_snapshot.h"
#include <string.h>
typedef struct { bool (*callback)(void *);void *context;bool interrupted; } checkpoint_t;
static bool check(void *context)
{
    checkpoint_t *c=context;
    if(c->callback && !c->callback(c->context)) { c->interrupted=true;return false; }
    return true;
}
void hf_coeff_snapshot_close(hf_coeff_snapshot_t *s)
{
    if(!s) return;
    hf_asset_verifier_cancel(&s->verifier);
    for(unsigned i=0;i<3;i++) if(s->streams[i]) fclose(s->streams[i]);
    memset(s,0,sizeof(*s)); /* Invalidate cache pointers before caller frees buffers. */
}
hf_coeff_status_t hf_coeff_snapshot_open(hf_coeff_snapshot_t *s,unsigned month,
    void *const buffers[3],const size_t sizes[3],bool (*checkpoint)(void *),void *context)
{
    if(!s || s->valid || s->streams[0] || s->streams[1] || s->streams[2]) return HF_COEFF_INVALID;
    memset(s,0,sizeof(*s));
    if(month<1 || month>12 || !buffers || !sizes) return HF_COEFF_INVALID;
    unsigned ids[]={(month-1)*2,(month-1)*2+1,HF_ASSET_COUNT-1};
    checkpoint_t c={.callback=checkpoint,.context=context};
    hf_coeff_status_t status=HF_COEFF_FORMAT;
    for(unsigned i=0;i<3;i++) {
        const hf_asset_descriptor_t *asset=hf_asset_descriptor(ids[i]);
        if(!buffers[i] || sizes[i]!=asset->bytes) { status=HF_COEFF_INVALID;goto failed; }
        s->streams[i]=fmemopen(buffers[i],sizes[i],"rb");if(!s->streams[i]) goto failed;
        hf_asset_verifier_init(&s->verifier);
        if(!hf_asset_verifier_begin_descriptor(&s->verifier,asset)) goto failed;
        while(s->verifier.status==HF_ASSET_READING) {
            if(checkpoint && !checkpoint(context)) { status=HF_COEFF_INTERRUPTED;goto failed; }
            hf_asset_verifier_step(&s->verifier,s->streams[i]);
        }
        if(s->verifier.status!=HF_ASSET_VERIFIED) { status=HF_COEFF_CORRUPT;goto failed; }
        ++s->verified;hf_asset_verifier_cancel(&s->verifier);
    }
    if(!hf_ionosphere_cache_bind(&s->map,s->streams[0]) ||
       !hf_noise_data_load_checked(&s->noise,s->streams[1],month,check,&c) ||
       !hf_variability_load_checked(&s->variation,s->streams[2],check,&c)) {
        if(c.interrupted) status=HF_COEFF_INTERRUPTED;
        goto failed;
    }
    if(checkpoint && !checkpoint(context)) { status=HF_COEFF_INTERRUPTED;goto failed; }
    s->month=month;s->valid=true;return HF_COEFF_OK;
failed:
    hf_coeff_snapshot_close(s);return status;
}
