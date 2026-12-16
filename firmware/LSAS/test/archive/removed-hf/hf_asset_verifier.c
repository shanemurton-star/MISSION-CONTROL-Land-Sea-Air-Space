#include "hf_asset_verifier.h"
#include <string.h>

#include "hf_asset_catalog.inc"
_Static_assert(sizeof(hf_asset_catalog)/sizeof(hf_asset_catalog[0])==HF_ASSET_COUNT,"HF catalog count");

const hf_asset_descriptor_t *hf_asset_descriptor(unsigned asset)
{ return asset<HF_ASSET_COUNT?&hf_asset_catalog[asset]:NULL; }

void hf_asset_verifier_init(hf_asset_verifier_t *check)
{
    if(!check) return;
    memset(check,0,sizeof(*check));
#ifdef ESP_PLATFORM
    check->hash=psa_hash_operation_init();
#endif
}

static void release_hash(hf_asset_verifier_t *check)
{
#ifdef ESP_PLATFORM
    psa_hash_abort(&check->hash);
#else
    memset(&check->hash,0,sizeof(check->hash));
#endif
}

void hf_asset_verifier_cancel(hf_asset_verifier_t *check)
{
    if(!check) return;
    release_hash(check); check->status=HF_ASSET_CANCELLED;
}

bool hf_asset_verifier_begin(hf_asset_verifier_t *check, unsigned asset)
{
    bool ok=hf_asset_verifier_begin_descriptor(check,hf_asset_descriptor(asset));
    if(check) check->asset=asset;
    return ok;
}

bool hf_asset_verifier_begin_descriptor(hf_asset_verifier_t *check,const hf_asset_descriptor_t *descriptor)
{
    if(!check) return false;
    release_hash(check); check->offset=0; check->descriptor=descriptor;
    check->status=HF_ASSET_IDLE;
    if(!descriptor || !descriptor->name || !descriptor->bytes) return false;
#ifdef ESP_PLATFORM
    bool ok=psa_crypto_init()==PSA_SUCCESS && psa_hash_setup(&check->hash,PSA_ALG_SHA_256)==PSA_SUCCESS;
#else
    bool ok=CC_SHA256_Init(&check->hash)==1;
#endif
    check->status=ok?HF_ASSET_READING:HF_ASSET_CRYPTO_ERROR;
    return ok;
}

static hf_asset_verify_status_t fail(hf_asset_verifier_t *check,hf_asset_verify_status_t status)
{ release_hash(check); return check->status=status; }

hf_asset_verify_status_t hf_asset_verifier_step(hf_asset_verifier_t *check, FILE *file)
{
    if(!check) return HF_ASSET_IO_ERROR;
    if(check->status!=HF_ASSET_READING) return check->status;
    const hf_asset_descriptor_t *asset=check->descriptor;
    if(!file || !asset || check->offset>asset->bytes ||
       fseek(file,0,SEEK_END) || ftell(file)!=(long)asset->bytes ||
       fseek(file,(long)check->offset,SEEK_SET)) return fail(check,HF_ASSET_IO_ERROR);
    size_t count=asset->bytes-check->offset;
    if(count>sizeof(check->buffer)) count=sizeof(check->buffer);
    if(fread(check->buffer,1,count,file)!=count || ferror(file)) return fail(check,HF_ASSET_IO_ERROR);
#ifdef ESP_PLATFORM
    bool ok=psa_hash_update(&check->hash,check->buffer,count)==PSA_SUCCESS;
#else
    bool ok=CC_SHA256_Update(&check->hash,check->buffer,(CC_LONG)count)==1;
#endif
    if(!ok) return fail(check,HF_ASSET_CRYPTO_ERROR);
    check->offset+=(uint32_t)count;
    if(check->offset<asset->bytes) return check->status;
    unsigned char digest[32];
#ifdef ESP_PLATFORM
    size_t length=0;
    ok=psa_hash_finish(&check->hash,digest,sizeof(digest),&length)==PSA_SUCCESS && length==sizeof(digest);
#else
    ok=CC_SHA256_Final(digest,&check->hash)==1;
#endif
    if(!ok) return fail(check,HF_ASSET_CRYPTO_ERROR);
    if(memcmp(digest,asset->sha256,sizeof(digest))) return fail(check,HF_ASSET_HASH_ERROR);
    release_hash(check);
    return check->status=HF_ASSET_VERIFIED;
}
