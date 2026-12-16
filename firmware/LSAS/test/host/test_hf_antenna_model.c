#include "hf_antenna_model.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    const double frequencies[]={3.6,7.1,10.12,14.1,18.1,21.1,24.93,28.1};
    for(unsigned type=0;type<3;type++) for(unsigned height=1;height<=100;height++)
        for(unsigned band=0;band<8;band++) {
            hf_antenna_model_status_t expected=type?HF_ANTENNA_TYPE_PENDING:
                band!=3?HF_ANTENNA_BAND_PENDING:height!=10?HF_ANTENNA_HEIGHT_PENDING:HF_ANTENNA_DIRECTIONAL_PILOT;
            assert(hf_antenna_model_match(type,height,frequencies[band])==expected);
            assert(strlen(hf_antenna_model_status_text(expected))>0);
        }
    assert(hf_antenna_model_match(3,10,14.1)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,0,14.1)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,101,14.1)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,10,NAN)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,10,INFINITY)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,10,1.59)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,10,30.01)==HF_ANTENNA_INVALID);
    assert(hf_antenna_model_match(0,10,14.100001)==HF_ANTENNA_BAND_PENDING);
    assert(hf_antenna_model_match(1,1,14.1)==HF_ANTENNA_TYPE_PENDING);
    assert(hf_antenna_model_match(0,5,14.1)==HF_ANTENNA_HEIGHT_PENDING);
    assert(hf_antenna_model_match(0,15,14.1)==HF_ANTENNA_HEIGHT_PENDING);
    puts("Antenna coverage: 2400 exact band/type/height combinations; no fallback and invalid inputs passed.");
}
