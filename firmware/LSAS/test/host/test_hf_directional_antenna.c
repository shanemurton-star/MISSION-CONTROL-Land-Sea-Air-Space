#include "hf_directional_antenna.h"
#include "P533.h"
#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *fixture(unsigned fault)
{
    FILE *file=tmpfile(); assert(file);
    fprintf(file,"Synthetic directional table\n4 parameters\n12.3 max\n%d type\n0 efficiency\n14 frequency\n",fault==1?14:13);
    for(unsigned a=0;a<360;a++) {
        fprintf(file,"%u",fault==2 && a==30 ? 31 : a);
        for(unsigned e=0;e<91;e++) {
            if(e && e%10==0) fputc('\n',file);
            if(fault==3 && a==0 && e==0) fputs(" nan",file);
            else fprintf(file," %g",(double)a-e*.25);
        }
        fputc('\n',file);
    }
    if(fault==4) fputs("extra data",file);
    if(fault==5) { assert(fflush(file)==0); assert(ftruncate(fileno(file),ftell(file)/2)==0); }
    rewind(file); return file;
}
static bool load(hf_directional_antenna_t *antenna,FILE *file,double rotation)
{
    if(!hf_directional_antenna_begin(antenna,file,rotation)) return false;
    for(unsigned a=0;a<360;a++) if(!hf_directional_antenna_step(antenna,file)) return false;
    return antenna->valid;
}
static void release(struct Antenna *a)
{
    for(int f=0;f<a->freqn;f++) {
        for(unsigned b=0;b<360;b++) free(a->pattern[f][b]);
        free(a->pattern[f]);
    }
    free(a->pattern); free(a->freqs);
}
int main(int argc,char **argv)
{
    assert(argc==2);
    void *library=dlopen("libp533.so",RTLD_NOW); assert(library);
    int (*read_reference)(struct Antenna *,FILE *,double,int)=dlsym(library,"ReadType13");
    double (*interpolate)(double,double,double,double,double,double)=dlsym(library,"BilinearInterpolation");
    assert(read_reference && interpolate);
    hf_directional_antenna_t antenna;
    assert(sizeof(antenna)<4096);
    unsigned comparisons=0;
    for(unsigned asset=0;asset<2;asset++) {
        FILE *file=asset ? fopen(argv[1],"rb") : fixture(0); assert(file);
        const unsigned rotations[]={0,1,90,179,359};
        for(unsigned rot=0;rot<5;rot++) {
            rewind(file); struct Antenna reference={0};
            /* Match upstream's integer cast after its rounded R2D conversion. */
            double radians=(rotations[rot]+.25)/57.2957795;
            assert(read_reference(&reference,file,radians,1)==RTN_READANTENNAPATTERNSOK);
            assert(load(&antenna,file,rotations[rot]+.25));
            assert(antenna.frequency_mhz==reference.freqs[0]);
            for(unsigned a=0;a<360;a++) for(unsigned e=0;e<91;e++) {
                double gain;
                assert(hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz,a,e,&gain));
                assert(gain==reference.pattern[0][a][e]); comparisons++;
            }
            for(unsigned a=0;a<360;a++) for(unsigned e=0;e<90;e+=7) {
                double bearing=a+.625,elevation=e+.125,gain;
                unsigned b=(a+1)%360;
                double expected=interpolate(reference.pattern[0][a][e],reference.pattern[0][b][e],
                    reference.pattern[0][a][e+1],reference.pattern[0][b][e+1],.125,.625);
                assert(hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz,bearing,elevation,&gain));
                assert(!memcmp(&gain,&expected,sizeof(gain))); comparisons++;
            }
            double gain;
            assert(hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz,360,90,&gain));
            assert(gain==reference.pattern[0][0][90]);
            release(&reference);
        }
        double unchanged=123;
        assert(!hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz+.1,0,0,&unchanged));
        assert(!hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz,NAN,0,&unchanged));
        assert(!hf_directional_antenna_gain(&antenna,file,antenna.frequency_mhz,0,91,&unchanged));
        assert(unchanged==123);
        assert(fflush(file)==0);
        if(!asset) {
            assert(ftruncate(fileno(file),10)==0);
            assert(!hf_directional_antenna_gain(&antenna,file,14,0,0,&unchanged));
            assert(unchanged==123);
        }
        fclose(file);
    }
    for(unsigned fault=1;fault<=5;fault++) {
        FILE *file=fixture(fault);
        assert(!load(&antenna,file,0) && !antenna.valid);
        fclose(file);
    }
    assert(!hf_directional_antenna_begin(&antenna,NULL,0) && !antenna.valid);
    assert(!hf_directional_antenna_begin(NULL,NULL,0));
    FILE *file=fixture(0);
    assert(!hf_directional_antenna_begin(&antenna,file,-1));
    assert(!hf_directional_antenna_begin(&antenna,file,NAN));
    assert(hf_directional_antenna_begin(&antenna,file,360));
    assert(hf_directional_antenna_step(&antenna,file));
    assert(!hf_directional_antenna_step(&antenna,NULL) && !antenna.valid && !antenna.indexing);
    fclose(file); dlclose(library);
    printf("Directional antenna: %u reference comparisons passed; index %zu bytes; malformed/truncated/frequency rejection passed.\n",comparisons,sizeof(antenna));
}
