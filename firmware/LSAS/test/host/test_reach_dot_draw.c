#include "reach_dot_draw.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    reach_dot_area_t full={-10,-10,590,300},out;
    const float coordinates[][2]={{90,-180},{-90,180},{0,0},{42.79f,-83.63f}};
    const int snrs[]={-20,-15,-5,0};
    for(unsigned i=0;i<4;i++) for(unsigned j=0;j<4;j++) {
        float lat=coordinates[i][0],lon=coordinates[i][1];int snr=snrs[j];
        int x=(int)lroundf((lon+180)/360*575),y=(int)lroundf((90-lat)/180*287);
        int size=REACH_DOT_DIAMETER_PX;
        assert(reach_dot_prepare(lat,lon,snr,0,0,&full,&out));
        assert(out.x1==x-(size-1)/2 && out.x2==x+size/2 && out.y1==y-(size-1)/2 && out.y2==y+size/2);
    }
    reach_dot_area_t header={0,-50,575,-10};assert(!reach_dot_prepare(0,0,0,0,0,&header,&out));
    int before=(REACH_DOT_DIAMETER_PX-1)/2;reach_dot_area_t edge={-before,-before,-before,-before};assert(reach_dot_prepare(90,-180,0,0,0,&edge,&out));
    assert(out.x1==-(REACH_DOT_DIAMETER_PX-1)/2 && out.x2==REACH_DOT_DIAMETER_PX/2); /* Preserve circle across partial clips. */
    assert(!reach_dot_prepare(NAN,0,0,0,0,&full,&out));
    assert(!reach_dot_prepare(0,INFINITY,0,0,0,&full,&out));
    assert(!reach_dot_prepare(91,0,0,0,0,&full,&out));
    assert(!reach_dot_prepare(0,181,0,0,0,&full,&out));
    reach_dot_area_t shifted={100,200,675,487};assert(reach_dot_prepare(90,-180,-20,100,200,&shifted,&out));assert(out.x1==100-(REACH_DOT_DIAMETER_PX-1)/2 && out.y1==200-(REACH_DOT_DIAMETER_PX-1)/2);
    assert(!reach_dot_prepare(0,0,0,0,0,NULL,&out));
    assert(!reach_dot_prepare(-90,180,INT_MAX,INT_MAX,INT_MAX,&full,&out));
    puts("Reach dot draw PASS: fixed physical diameter, original projection, partial clips, off-map damage, finite bounds and origin alignment");
}
