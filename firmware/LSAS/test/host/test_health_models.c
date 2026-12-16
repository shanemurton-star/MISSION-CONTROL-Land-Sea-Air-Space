#include "resource_health.h"
#include "ui_delay_history.h"
#include <assert.h>
#include <stdio.h>
int main(void){health_resource_t r={1000,110,true,false};bool low=false;health_resource_warning(&r,&low);assert(low);r.free=140;health_resource_warning(&r,&low);assert(low);r.free=170;health_resource_warning(&r,&low);assert(!low);r.free=1100;health_resource_warning(&r,&low);assert(!r.valid&&!low);r=(health_resource_t){0,0,true,false};health_resource_warning(&r,&low);assert(!r.valid);
 ui_delay_history_t h={0};uint32_t out[60];unsigned count;ui_delay_history_add(&h,100000,3);ui_delay_history_add(&h,2100000,7);ui_delay_history_copy(&h,out,&count);assert(count==1&&out[0]==7);ui_delay_history_add(&h,8100000,2000);ui_delay_history_copy(&h,out,&count);assert(count==4&&out[1]==UI_DELAY_MISSING&&out[2]==UI_DELAY_MISSING&&out[3]==2000);for(unsigned i=0;i<100;i++)ui_delay_history_add(&h,10100000+i*2000000LL,i);ui_delay_history_copy(&h,out,&count);assert(count==60&&out[59]==99);puts("Resource pools, missing intervals, partial history, ring bound and hysteresis PASS");}
