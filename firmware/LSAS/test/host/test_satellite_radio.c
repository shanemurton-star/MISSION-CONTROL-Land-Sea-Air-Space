#include "satellite_radio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    const unsigned catalogs[]={25544,27607,43017,44909,24278,7530,28654,33591};
    for(unsigned i=0;i<8;i++) {
        const satellite_radio_profile_t *p=satellite_radio_profile(catalogs[i]);
        assert(p && p->catalog==catalogs[i] && p->role[0] && p->radio[0] && p->notes[0] && p->source[0]);
    }
    assert(!satellite_radio_profile(0) && !satellite_radio_profile(123456));
    assert(strstr(satellite_radio_profile(43017)->radio,"No access tone"));
    assert(strstr(satellite_radio_profile(7530)->radio,"MODE A") && strstr(satellite_radio_profile(7530)->radio,"MODE B"));
    assert(strstr(satellite_radio_profile(28654)->radio,"NO ACTIVE") && strstr(satellite_radio_profile(33591)->notes,"decommissioned"));
    puts("Satellite radio references PASS: catalog mapping, unknown fallback, dual mode and retired-service warnings");
}
