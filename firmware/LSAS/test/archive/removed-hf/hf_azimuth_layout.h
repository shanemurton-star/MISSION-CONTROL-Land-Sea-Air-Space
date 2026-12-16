#pragma once
#include <stdbool.h>
/* Closed display curve 0..360; relative rotation 0..359, not station bearing. */
static inline bool hf_azimuth_index(unsigned azimuth,unsigned rotation,unsigned *index)
{
    if(!index || azimuth>360 || rotation>=360) return false;
    *index=(azimuth+360-rotation)%360;
    return true;
}
