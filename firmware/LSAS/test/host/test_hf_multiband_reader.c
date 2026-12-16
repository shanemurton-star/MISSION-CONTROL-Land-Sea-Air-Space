/* Compare the firmware reader to binary samples from the original NEC reports.
 * Host oracle is little-endian doubles; these are test files, not SD assets. */
#include "hf_directional_antenna.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static double expected[360][91];
int main(int argc,char **argv)
{
    assert(argc==4);
    FILE *oracle=fopen(argv[2],"rb");assert(oracle);
    assert(fread(expected,sizeof(expected),1,oracle)==1);
    assert(fgetc(oracle)==EOF);fclose(oracle);
    FILE *file=fopen(argv[1],"rb");assert(file);
    double frequency=strtod(argv[3],NULL);unsigned comparisons=0;
    const unsigned rotations[]={0,1,90,179,359};
    for(unsigned r=0;r<5;r++) {
        hf_directional_antenna_t antenna;rewind(file);
        assert(hf_directional_antenna_begin(&antenna,file,rotations[r]));
        for(unsigned a=0;a<360;a++) assert(hf_directional_antenna_step(&antenna,file));
        assert(antenna.valid && antenna.frequency_mhz==frequency);
        for(unsigned a=0;a<360;a++) for(unsigned e=0;e<91;e++) {
            double actual;unsigned native=(a+360-rotations[r])%360;
            assert(hf_directional_antenna_gain(&antenna,file,frequency,a,e,&actual));
            assert(fabs(actual-expected[native][e])<1e-9);comparisons++;
            if(e<90) {
                unsigned next=(native+1)%360;
                double interpolated=(expected[native][e]+expected[next][e]+
                                     expected[native][e+1]+expected[next][e+1])/4;
                assert(hf_directional_antenna_gain(&antenna,file,frequency,a+.5,e+.5,&actual));
                assert(fabs(actual-interpolated)<1e-9);comparisons++;
            }
        }
        double unchanged=123;
        assert(!hf_directional_antenna_gain(&antenna,file,frequency+.1,0,0,&unchanged));
        assert(unchanged==123);
    }
    fclose(file);printf("NEC oracle reader PASS: %s / %u comparisons\n",argv[1],comparisons);
    return 0;
}
