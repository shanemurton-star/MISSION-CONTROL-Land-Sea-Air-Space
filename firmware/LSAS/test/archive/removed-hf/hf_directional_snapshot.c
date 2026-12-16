#include "hf_directional_snapshot.h"
#include <string.h>

void hf_directional_snapshot_close(hf_directional_snapshot_t *snapshot)
{
    if(!snapshot) return;
    hf_asset_verifier_cancel(&snapshot->verifier);
    if(snapshot->stream) fclose(snapshot->stream);
    memset(snapshot,0,sizeof(*snapshot));
}
hf_snapshot_status_t hf_directional_snapshot_open(hf_directional_snapshot_t *s,
    void *buffer,size_t bytes,const hf_asset_descriptor_t *asset,unsigned rotation,
    bool (*checkpoint)(void *),void *context)
{
    /* An open owner must be closed explicitly: never leak/replace its stream. */
    if(!s || s->stream) return HF_SNAPSHOT_INVALID;
    memset(s,0,sizeof(*s));
    if(!buffer || !asset || !asset->bytes || bytes!=asset->bytes || rotation>359) return HF_SNAPSHOT_INVALID;
    s->stream=fmemopen(buffer,bytes,"rb");if(!s->stream) return HF_SNAPSHOT_FORMAT;
    hf_snapshot_status_t status=HF_SNAPSHOT_FORMAT;
    hf_asset_verifier_init(&s->verifier);
    if(!hf_asset_verifier_begin_descriptor(&s->verifier,asset)) goto failed;
    while(s->verifier.status==HF_ASSET_READING) {
        if(checkpoint && !checkpoint(context)) { status=HF_SNAPSHOT_INTERRUPTED;goto failed; }
        hf_asset_verifier_step(&s->verifier,s->stream);
    }
    if(s->verifier.status!=HF_ASSET_VERIFIED) { status=HF_SNAPSHOT_CORRUPT;goto failed; }
    if(!hf_directional_antenna_begin(&s->antenna,s->stream,rotation)) goto failed;
    for(unsigned azimuth=0;azimuth<360;azimuth++) {
        if(checkpoint && !checkpoint(context)) { status=HF_SNAPSHOT_INTERRUPTED;goto failed; }
        if(!hf_directional_antenna_step(&s->antenna,s->stream)) goto failed;
    }
    hf_asset_verifier_cancel(&s->verifier);return HF_SNAPSHOT_OK;
failed:
    hf_directional_snapshot_close(s);return status;
}
