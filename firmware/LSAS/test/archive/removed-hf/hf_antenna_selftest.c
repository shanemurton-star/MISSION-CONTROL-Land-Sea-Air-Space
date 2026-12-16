#include "hf_antenna_selftest.h"
#include "hf_directional_antenna.h"
#include <errno.h>
#include <math.h>
#include <string.h>

typedef struct { const char *data; size_t size; long position; } stream_t;
static int read_stream(void *cookie,char *out,int count)
{
    stream_t *stream=cookie;
    size_t available=stream->size-(size_t)stream->position;
    size_t copied=(size_t)count<available?(size_t)count:available;
    memcpy(out,stream->data+stream->position,copied); stream->position+=(long)copied;
    return (int)copied;
}
static fpos_t seek_stream(void *cookie,fpos_t offset,int whence)
{
    stream_t *stream=cookie;
    long base=whence==SEEK_SET?0:whence==SEEK_CUR?stream->position:
        whence==SEEK_END?(long)stream->size:-1;
    if(base<0 || offset < -base || offset>(long)stream->size-base) { errno=EINVAL; return -1; }
    stream->position=base+offset; return stream->position;
}
static bool check(hf_antenna_selftest_checkpoint_t checkpoint,void *context)
{ return !checkpoint || checkpoint(context); }
bool hf_antenna_selftest(char *buffer,size_t capacity,unsigned *comparisons,
    hf_antenna_selftest_checkpoint_t checkpoint,void *context)
{
    if(!buffer || capacity<HF_ANTENNA_SELFTEST_BYTES || !comparisons) return false;
    *comparisons=0;
    int length=snprintf(buffer,capacity,"SYNTHETIC DIAGNOSTIC / NOT A PHYSICAL ANTENNA\n4 parameters\n12 max\n13 type\n0 efficiency\n14 frequency\n");
    if(length<0 || (size_t)length>=capacity) return false;
    size_t used=(size_t)length;
    for(unsigned a=0;a<360;a++) {
        length=snprintf(buffer+used,capacity-used,"%u",a);
        if(length<0 || (size_t)length>=capacity-used) return false;
        used+=(size_t)length;
        for(unsigned e=0;e<91;e++) {
            length=snprintf(buffer+used,capacity-used,"%s%8.3f",e && e%10==0?"\n":" ",a*.125-e*.25);
            if(length<0 || (size_t)length>=capacity-used) return false;
            used+=(size_t)length;
        }
        if(used+2>=capacity) return false;
        buffer[used++]='\n'; buffer[used]=0;
        if(!check(checkpoint,context)) return false;
    }
    stream_t stream={.data=buffer,.size=used};
    FILE *file=funopen(&stream,read_stream,NULL,seek_stream,NULL);
    if(!file) return false;
    hf_directional_antenna_t antenna;
    bool passed=false;
    const unsigned rotations[]={0,90,359};
    const double bearings[]={0,.25,89.5,180,359.75,360};
    const double elevations[]={0,.125,45.5,90};
    for(unsigned rotation=0;rotation<3;rotation++) {
        if(!hf_directional_antenna_begin(&antenna,file,rotations[rotation])) goto done;
        for(unsigned a=0;a<360;a++)
            if(!hf_directional_antenna_step(&antenna,file) || !check(checkpoint,context)) goto done;
        for(unsigned b=0;b<6;b++) for(unsigned e=0;e<4;e++) {
            unsigned left=((unsigned)floor(bearings[b])+360-rotations[rotation])%360;
            unsigned right=((unsigned)ceil(bearings[b])+360-rotations[rotation])%360;
            double fraction=bearings[b]-floor(bearings[b]);
            double expected=((1-fraction)*left+fraction*right)*.125-elevations[e]*.25;
            double actual;
            if(!hf_directional_antenna_gain(&antenna,file,14,bearings[b],elevations[e],&actual) ||
                fabs(actual-expected)>1e-12 || !check(checkpoint,context)) goto done;
            (*comparisons)++;
        }
    }
    passed=*comparisons==72;
done:
    fclose(file); return passed;
}
