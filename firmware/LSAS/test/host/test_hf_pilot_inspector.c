#include "hf_pilot_inspector.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    hf_pilot_inspector_t view={.elevation=30};
    hf_pilot_samples_t tx={.peak_elevation=17},rx={.peak_elevation=89};
    for(unsigned e=0;e<=90;e++) { tx.net_curve_cdb[e]=(int16_t)(-12000+e*170);rx.net_curve_cdb[e]=(int16_t)(4000-e*170); }
    assert(!hf_pilot_inspector_action(&view,HF_INSPECT_PLUS));
    assert(hf_pilot_inspector_load(&view,&tx,&rx,true) && view.elevation==30);
    for(unsigned e=0;e<=90;e++) {
        assert(view.tx[e]==tx.net_curve_cdb[e] && view.rx[e]==rx.net_curve_cdb[e]);
        view.elevation=e;assert(hf_pilot_inspector_action(&view,HF_INSPECT_MINUS));
        assert(view.elevation==(e<5?0:e-5));
        view.elevation=e;assert(hf_pilot_inspector_action(&view,HF_INSPECT_PLUS));
        assert(view.elevation==(e>85?90:e+5));
    }
    assert(hf_pilot_inspector_action(&view,HF_INSPECT_TX_PEAK) && view.elevation==17);
    assert(hf_pilot_inspector_action(&view,HF_INSPECT_RX_PEAK) && view.elevation==89);
    assert(!hf_pilot_inspector_action(&view,(hf_inspect_action_t)99) && view.elevation==89);
    /* Source mutation cannot change the captured display. Stale/current/failure
     * transitions disable controls until a fresh complete pair is loaded. */
    tx.net_curve_cdb[17]=0;assert(view.tx[17]!=0);
    assert(!hf_pilot_inspector_load(&view,&tx,&rx,false) && !view.ready);
    assert(!hf_pilot_inspector_action(&view,HF_INSPECT_TX_PEAK) && view.elevation==89);
    assert(hf_pilot_inspector_load(&view,&tx,&rx,true));
    tx.net_curve_cdb[90]=4001;assert(!hf_pilot_inspector_load(&view,&tx,&rx,true) && !view.ready);
    tx.net_curve_cdb[90]=-12001;assert(!hf_pilot_inspector_load(&view,&tx,&rx,true) && !view.ready);
    tx.net_curve_cdb[90]=0;rx.peak_elevation=91;
    assert(!hf_pilot_inspector_load(&view,&tx,&rx,true) && !view.ready);rx.peak_elevation=90;
    view.elevation=91;assert(hf_pilot_inspector_load(&view,&tx,&rx,true) && view.elevation==30);
    assert(!hf_pilot_inspector_load(&view,NULL,&rx,true) && !view.ready);
    assert(!hf_pilot_inspector_load(&view,&tx,NULL,true) && !view.ready);
    assert(!hf_pilot_inspector_load(NULL,&tx,&rx,true));
    assert(!hf_pilot_inspector_action(NULL,HF_INSPECT_PLUS));
    puts("Pilot inspector: 91 elevations, boundary steps, independent peaks, snapshot, stale/invalid/failure/restart passed.");
}
