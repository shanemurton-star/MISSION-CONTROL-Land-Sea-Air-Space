#include "satellite_pass_view.h"
#include <math.h>

bool satellite_pass_in_progress(const satellite_record_t *satellite)
{
    return satellite && satellite->above_horizon && isfinite(satellite->elevation) &&
           isfinite(satellite->azimuth) && satellite->elevation >= 0.0f;
}
satellite_overview_t satellite_overview_collect(const satellite_snapshot_t *snapshot,uint32_t now)
{
    satellite_overview_t out={.active_index=-1,.next_index=-1};
    if(!snapshot)return out;
    for(unsigned i=0;i<SATELLITE_COUNT;i++) {
        const satellite_record_t *sat=&snapshot->satellites[i];
        if(satellite_pass_in_progress(sat)) {
            out.overhead++;
            if(out.active_index<0||sat->elevation>snapshot->satellites[out.active_index].elevation)out.active_index=(int)i;
        } else if(sat->valid&&sat->aos_utc>now&&
                  (out.next_index<0||sat->aos_utc<snapshot->satellites[out.next_index].aos_utc))out.next_index=(int)i;
    }
    return out;
}
static bool before(const satellite_record_t *a, const satellite_record_t *b)
{
    bool active_a = satellite_pass_in_progress(a), active_b = satellite_pass_in_progress(b);
    if (active_a != active_b) return active_a;
    return active_a ? a->elevation > b->elevation : a->aos_utc < b->aos_utc;
}
size_t satellite_pass_order(const satellite_snapshot_t *snapshot, uint32_t now,
                            uint8_t order[SATELLITE_COUNT])
{
    if (!snapshot || !order) return 0;
    size_t count = 0;
    for (unsigned i = 0; i < SATELLITE_COUNT; ++i) {
        const satellite_record_t *satellite = &snapshot->satellites[i];
        if (satellite_pass_in_progress(satellite) || (satellite->valid && satellite->aos_utc > now))
            order[count++] = i;
    }
    for (size_t i = 1; i < count; ++i) {
        uint8_t value = order[i]; size_t position = i;
        while (position && before(&snapshot->satellites[value], &snapshot->satellites[order[position-1]])) {
            order[position] = order[position-1]; --position;
        }
        order[position] = value;
    }
    return count;
}
