#include "hf_azimuth_layout.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    for(unsigned r=0;r<360;r++) for(unsigned a=0;a<=360;a++) {
        unsigned i=999;assert(hf_azimuth_index(a,r,&i));
        assert(i<360 && (i+r)%360==a%360);
    }
    unsigned i=999;
    assert(!hf_azimuth_index(361,0,&i) && i==999);
    assert(!hf_azimuth_index(0,360,&i) && i==999);
    assert(!hf_azimuth_index(0,0,NULL));
    puts("Azimuth layout: 129960 rotation indices, closed endpoints and invalid inputs passed.");
}
