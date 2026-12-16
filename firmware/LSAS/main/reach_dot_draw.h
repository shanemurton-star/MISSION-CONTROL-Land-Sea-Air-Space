#pragma once
#include <stdbool.h>
#include <math.h>
#include <stdint.h>
#include <limits.h>
#ifndef REACH_DOT_DIAMETER_PX
#define REACH_DOT_DIAMETER_PX 3
#endif
#if REACH_DOT_DIAMETER_PX < 1 || REACH_DOT_DIAMETER_PX > 4
#error "Ordinary reception dots must be 1..4 physical pixels"
#endif
typedef struct { int x1,y1,x2,y2; } reach_dot_area_t;
/* Same 576x288 projection. Fixed physical diameter, independent of SNR.
 * Even diameters are anchored with their extra pixel to the right/bottom.
 * Clip only rejects invisible dots; it never changes a visible dot's shape. */
static inline bool reach_dot_prepare(float latitude,float longitude,int snr,
    int origin_x,int origin_y,const reach_dot_area_t *clip,reach_dot_area_t *out)
{
    if(!clip || !out || clip->x1>clip->x2 || clip->y1>clip->y2 ||
        !isfinite(latitude) || !isfinite(longitude) || latitude < -90 || latitude > 90 ||
        longitude < -180 || longitude > 180) return false;
    (void)snr;
    int64_t x=(int64_t)origin_x+lroundf((longitude+180.0f)/360.0f*575.0f);
    int64_t y=(int64_t)origin_y+lroundf((90.0f-latitude)/180.0f*287.0f);
    int before=(REACH_DOT_DIAMETER_PX-1)/2,after=REACH_DOT_DIAMETER_PX/2;
    if(x-before<INT_MIN || y-before<INT_MIN || x+after>INT_MAX || y+after>INT_MAX)return false;
    reach_dot_area_t area={(int)x-before,(int)y-before,(int)x+after,(int)y+after};
    if(area.x2<clip->x1 || area.x1>clip->x2 || area.y2<clip->y1 || area.y1>clip->y2) return false;
    *out=area;return true;
}
