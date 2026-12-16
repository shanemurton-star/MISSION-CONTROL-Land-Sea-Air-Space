#include "hf_asset_verifier.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static FILE *asset_open(const char *root,unsigned asset)
{
    char path[1024]; const hf_asset_descriptor_t *description=hf_asset_descriptor(asset);
    assert(description && snprintf(path,sizeof(path),"%s/%s",root,description->name)<(int)sizeof(path));
    FILE *file=fopen(path,"rb"); assert(file); return file;
}

int main(int argc,char **argv)
{
    assert(argc==2);
    hf_asset_verifier_t *check=calloc(1,sizeof(*check)); assert(check);
    hf_asset_verifier_init(check);
    unsigned steps=0;
    for(unsigned asset=0;asset<HF_ASSET_COUNT;asset++) {
        assert(hf_asset_verifier_begin(check,asset));
        while(check->status==HF_ASSET_READING) {
            /* Reopen each chunk: no retained stream between SD lock leases. */
            FILE *file=asset_open(argv[1],asset); uint32_t before=check->offset;
            hf_asset_verifier_step(check,file); fclose(file); ++steps;
            assert(check->offset-before<=HF_ASSET_VERIFY_CHUNK);
        }
        assert(check->status==HF_ASSET_VERIFIED && check->offset==hf_asset_descriptor(asset)->bytes);
        assert(hf_asset_verifier_step(check,NULL)==HF_ASSET_VERIFIED);
    }
    assert(!hf_asset_descriptor(HF_ASSET_COUNT));
    assert(!hf_asset_verifier_begin(check,HF_ASSET_COUNT));
    assert(hf_asset_verifier_begin(check,0));
    hf_asset_verifier_cancel(check);
    assert(hf_asset_verifier_step(check,NULL)==HF_ASSET_CANCELLED);
    assert(hf_asset_verifier_begin(check,0));
    assert(hf_asset_verifier_step(check,NULL)==HF_ASSET_IO_ERROR);
    FILE *short_file=tmpfile(); assert(short_file);
    assert(fputc(0,short_file)!=EOF && fflush(short_file)==0);
    assert(hf_asset_verifier_begin(check,0));
    assert(hf_asset_verifier_step(check,short_file)==HF_ASSET_IO_ERROR); fclose(short_file);
    unsigned asset=HF_ASSET_COUNT-1;
    FILE *source=asset_open(argv[1],asset), *corrupt=tmpfile(); assert(corrupt);
    unsigned char data[4096]; size_t count;
    while((count=fread(data,1,sizeof(data),source))) assert(fwrite(data,1,count,corrupt)==count);
    assert(!ferror(source)); fclose(source);
    rewind(corrupt); int first=fgetc(corrupt); assert(first!=EOF);
    rewind(corrupt); assert(fputc(first^1,corrupt)!=EOF && fflush(corrupt)==0);
    assert(hf_asset_verifier_begin(check,asset));
    while(check->status==HF_ASSET_READING) hf_asset_verifier_step(check,corrupt);
    assert(check->status==HF_ASSET_HASH_ERROR);
    assert(hf_asset_verifier_step(check,corrupt)==HF_ASSET_HASH_ERROR); fclose(corrupt);
    /* Restart discards partial digest from a different file. */
    assert(hf_asset_verifier_begin(check,0)); source=asset_open(argv[1],0);
    assert(hf_asset_verifier_step(check,source)==HF_ASSET_READING); fclose(source);
    assert(hf_asset_verifier_begin(check,asset) && check->offset==0);
    source=asset_open(argv[1],asset);
    while(check->status==HF_ASSET_READING) hf_asset_verifier_step(check,source);
    assert(check->status==HF_ASSET_VERIFIED); fclose(source);
    hf_asset_verifier_cancel(check); free(check);
    printf("HF asset verifier: 25 exact hashes, %u bounded/reopened steps, corruption/truncation/cancel/restart passed.\n",steps);
}
