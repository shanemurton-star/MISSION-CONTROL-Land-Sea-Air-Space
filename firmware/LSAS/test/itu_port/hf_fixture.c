#include "hf_fixture.h"
#include <errno.h>
#include <math.h>
#include <string.h>
#include <limits.h>

#define MAP_BYTES 5598912L
#define MAP_SIZE (2L * MAP_BYTES + 20L)
#define FIXED_BYTES (16U + 26112U + 65664U)
_Static_assert(sizeof(double)==8 && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__, "Fixture ABI requires little-endian binary64");
static uint32_t u32(const unsigned char *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static double number(const unsigned char *p)
{ double value; memcpy(&value,p,8); return value; }
static int read_fixture(void *context,char *buffer,int count)
{
    hf_fixture_t *fixture=context;
    int done=0;
    while(done<count && fixture->position<MAP_SIZE) {
        long relative=fixture->position%(MAP_BYTES+10L);
        const unsigned char *data=NULL;
        unsigned available=0;
        static const unsigned char head[]={0xff,0xc0,0x6e,0x55,0};
        static const unsigned char tail[]={0xc0,0x6e,0x55,0,0xff};
        if(relative<5) { data=head+relative; available=5-relative; }
        else if(relative>=MAP_BYTES+5) { data=tail+(relative-MAP_BYTES-5); available=MAP_BYTES+10-relative; }
        else {
            unsigned lo=0,hi=fixture->record_count;
            while(lo<hi) { unsigned mid=lo+(hi-lo)/2;
                if(u32(fixture->records+100U*mid)<=fixture->position) lo=mid+1; else hi=mid;
            }
            if(lo) {
                const unsigned char *record=fixture->records+100U*(lo-1);
                long delta=fixture->position-u32(record);
                if(delta>=0 && delta<96) { data=record+4+delta; available=96-delta; }
            }
        }
        if(!data) { errno=EIO; return done?done:-1; }
        unsigned copied=(unsigned)(count-done)<available?(unsigned)(count-done):available;
        memcpy(buffer+done,data,copied); fixture->position+=copied; done+=copied;
    }
    return done;
}
static fpos_t seek_fixture(void *context,fpos_t offset,int whence)
{
    hf_fixture_t *fixture=context;
    long base=whence==SEEK_SET?0:whence==SEEK_CUR?fixture->position:whence==SEEK_END?MAP_SIZE:-1;
    if(base<0 || offset < -base || offset > MAP_SIZE-base) { errno=EINVAL; return -1; }
    fixture->position=base+offset; return fixture->position;
}
FILE *hf_fixture_open(hf_fixture_t *fixture,const unsigned char *data,size_t size,
                      hf_noise_data_t *noise,hf_variability_t *variation)
{
    if(!fixture || !noise || !variation) return NULL;
    memset(fixture,0,sizeof(*fixture)); noise->valid=false; variation->valid=false;
    if(!data || size<FIXED_BYTES) return NULL;
    bool directional=!memcmp(data,"HFP4DX01",8);
    if(!directional && memcmp(data,"HFP4FX01",8)) return NULL;
    unsigned records=u32(data+8),samples=u32(data+12);
    if(!records || records>4096 || samples!=8 || size!=FIXED_BYTES+88U*samples+100U*records) return NULL;
    const unsigned char *p=data+16;
    double *arrays[]={noise->fakp,noise->fakabp,noise->dud,noise->fam,variation->values};
    const unsigned counts[]={2784,12,300,168,HF_VARIABILITY_VALUES};
    for(unsigned array=0;array<5;array++) for(unsigned i=0;i<counts[array];i++,p+=8) {
        double value=number(p); if(!isfinite(value) || (array==4 && value<=0)) return NULL;
        arrays[array][i]=value;
    }
    fixture->samples=p; fixture->sample_count=samples;fixture->directional=directional;
    fixture->records=p+88U*samples; fixture->record_count=records;
    uint32_t previous=0;
    for(unsigned i=0;i<records;i++) {
        uint32_t offset=u32(fixture->records+100U*i);
        long relative=offset%(MAP_BYTES+10L);
        if(offset>=MAP_SIZE || (i && offset<=previous) || relative<5 ||
           relative+96>MAP_BYTES+5 || (relative-5)%96) return NULL;
        previous=offset;
    }
    FILE *file=funopen(fixture,read_fixture,NULL,seek_fixture,NULL);
    if(!file) return NULL;
    /* Avoid prefetching absent blocks; no unknown map cells are fabricated. */
    if(setvbuf(file,NULL,_IONBF,0)) { fclose(file); return NULL; }
    noise->month=10; noise->valid=true; variation->valid=true;
    return file;
}
bool hf_fixture_case(const hf_fixture_t *fixture,unsigned index,struct PathData *path,double expected[7])
{
    if(!fixture || !path || !expected || index>=fixture->sample_count) return false;
    const unsigned char *p=fixture->samples+88U*index;
    double values[11];
    for(unsigned i=0;i<11;i++) { values[i]=number(p+8U*i); if(!isfinite(values[i])) return false; }
    int packed=(int)values[3]; if(values[3]!=packed || packed<0 || packed>=48) return false;
    if(fixture->directional && values[2]!=14.1) return false;
    path->year=2026; path->month=9; path->hour=packed%24; path->SorL=packed/24;
    path->SSN=80; path->Modulation=ANALOG; path->frequency=values[2];
    path->BW=3000; path->txpower=-10; path->SNRr=20; path->SNRXXp=90; path->SIRr=10;
    path->A=10; path->TW=5; path->FW=50; path->T0=1; path->F0=1;
    path->noiseP.ManMadeNoise=RESIDENTIAL;
    path->L_tx.lat=42.79*0.0174532925; path->L_tx.lng=-83.63*0.0174532925;
    path->L_rx.lat=values[0]; path->L_rx.lng=values[1]; path->hf_isotropic=fixture->directional?0:1;
    path->hf_iso_tx=path->hf_iso_rx=0;
    memcpy(expected,values+4,7*sizeof(double)); return true;
}
