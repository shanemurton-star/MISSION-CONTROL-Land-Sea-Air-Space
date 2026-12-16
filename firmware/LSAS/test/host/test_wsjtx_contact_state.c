#include "wsjtx_contact_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    wsjtx_result_t current={.revision=10,.callbook_valid=true,.dial_frequency_hz=7074000};
    strcpy(current.callsign,"NP4PS");strcpy(current.grid,"FK68");strcpy(current.callbook_name,"Juan");strcpy(current.callbook_country,"United States");strcpy(current.callbook_image_url,"profile.jpg");strcpy(current.lookup_status,"QRZ LOOKUP COMPLETE");
    wsjtx_result_t radio=current;radio.callbook_valid=false;radio.callbook_name[0]=0;radio.revision=3;strcpy(radio.radio_state,"MONITORING");
    wsjtx_contact_merge_radio(&current,&radio);assert(current.revision==11 && current.callbook_valid && !strcmp(current.callbook_name,"Juan") && !strcmp(current.radio_state,"MONITORING"));
    for(unsigned i=0;i<200;i++) {
        radio=current;strcpy(radio.radio_state,i%2?"TRANSMITTING":"MONITORING");
        radio.transmitting=i%2!=0;radio.decoding=i%2==0;
        radio.callsign[0]=radio.grid[0]=0;
        wsjtx_contact_selection(&radio,current.callsign,current.grid);
        wsjtx_contact_merge_radio(&current,&radio);
        assert(!strcmp(current.callsign,"NP4PS") && !strcmp(current.grid,"FK68") && !strcmp(current.callbook_image_url,"profile.jpg"));
        assert(!wsjtx_contact_needs_lookup(&current));
        assert(current.transmitting==(i%2!=0) && current.decoding==(i%2==0));
    }
    radio=current;strcpy(radio.callsign,"K1ABC");strcpy(radio.grid,"FN42");wsjtx_contact_selection(&radio,current.callsign,current.grid);
    assert(!radio.callbook_valid && !radio.callbook_name[0] && !radio.callbook_image_url[0] && wsjtx_contact_needs_lookup(&radio));
    assert(wsjtx_contact_should_lookup(&radio,"NP4PS") && !wsjtx_contact_should_lookup(&radio,"K1ABC"));
    assert(wsjtx_contact_should_lookup(&radio,"")); /* explicit configuration reset */
    wsjtx_contact_merge_radio(&current,&radio);assert(!strcmp(current.callsign,"K1ABC") && !current.callbook_valid);
    /* A stale listener copy cannot resurrect data invalidated by configuration. */
    radio=current;radio.callbook_valid=true;strcpy(radio.callbook_name,"Old provider");
    current.callbook_name[0]=0;wsjtx_contact_merge_radio(&current,&radio);assert(!current.callbook_valid && !current.callbook_name[0]);
    wsjtx_result_t empty={0};wsjtx_contact_selection(&empty,"","");assert(!empty.callsign[0] && !wsjtx_contact_needs_lookup(&empty) && !wsjtx_contact_needs_lookup(NULL));
    puts("WSJT-X contact state PASS: TX/monitor cycles, blank selection retention, stale-listener merge, true contact invalidation, image retention, config invalidation and monotonic revisions");
}
