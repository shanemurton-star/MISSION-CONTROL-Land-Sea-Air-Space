#include <assert.h>
#include <stdio.h>
#include "hf_grid_layout.h"

int main(void)
{
    hf_grid_line_t line;
    for(unsigned i=0;i<30;i++) {
        assert(hf_grid_boundary(i,&line));
        assert(line.x1>=0 && line.x2<864 && line.y1>=0 && line.y2<240);
        if(i<23) assert(line.x1==(int)(i+1)*36 && line.x1==line.x2 && line.y1==0 && line.y2==239);
        else assert(line.y1==(int)(i-22)*30 && line.y1==line.y2 && line.x1==0 && line.x2==863);
    }
    line=(hf_grid_line_t){1,2,3,4};
    assert(!hf_grid_boundary(30,&line) && line.x1==1 && line.y2==4);
    assert(!hf_grid_boundary(0,NULL));
    for(unsigned hour=0;hour<24;hour++) {
        assert(hf_grid_hour(hour,&line));
        assert(line.x1==(int)hour*36 && line.x2==line.x1+35 && line.y1==0 && line.y2==239);
    }
    line=(hf_grid_line_t){1,2,3,4};
    assert(!hf_grid_hour(24,&line) && line.x1==1 && line.y2==4);
    assert(!hf_grid_hour(0,NULL));
    for(unsigned b=0;b<8;b++) for(unsigned h=0;h<24;h++) {
        unsigned band=99,hour=99;
        assert(hf_grid_pick(h*36,b*30,&band,&hour) && band==b && hour==h);
        assert(hf_grid_pick(h*36+35,b*30+29,&band,&hour) && band==b && hour==h);
    }
    const int bad[][2]={{-1,0},{0,-1},{864,0},{0,240},{864,240}};
    for(unsigned i=0;i<5;i++) {
        unsigned band=77,hour=88;
        assert(!hf_grid_pick(bad[i][0],bad[i][1],&band,&hour) && band==77 && hour==88);
    }
    unsigned output=77;
    assert(!hf_grid_pick(0,0,NULL,&output) && output==77);
    assert(!hf_grid_pick(0,0,&output,NULL) && output==77);
    assert(!hf_grid_pick(0,0,&output,&output) && output==77);
    for(unsigned b=0;b<8;b++) for(unsigned h=0;h<24;h++) {
        for(int action=0;action<4;action++) {
            unsigned nb=99,nh=99;
            assert(hf_grid_step(b,h,(hf_grid_step_t)action,&nb,&nh));
            assert(nb==(action==0?(b+7)%8:action==1?(b+1)%8:b));
            assert(nh==(action==2?(h+23)%24:action==3?(h+1)%24:h));
            unsigned rb,rh;
            assert(hf_grid_step(nb,nh,(hf_grid_step_t)(action^1),&rb,&rh) && rb==b && rh==h);
        }
    }
    unsigned nb=77,nh=88;
    assert(!hf_grid_step(8,0,HF_GRID_BAND_NEXT,&nb,&nh) && nb==77 && nh==88);
    assert(!hf_grid_step(0,24,HF_GRID_HOUR_NEXT,&nb,&nh) && nb==77 && nh==88);
    assert(!hf_grid_step(0,0,(hf_grid_step_t)-1,&nb,&nh) && nb==77 && nh==88);
    assert(!hf_grid_step(0,0,(hf_grid_step_t)4,&nb,&nh) && nb==77 && nh==88);
    assert(!hf_grid_step(0,0,HF_GRID_BAND_NEXT,NULL,&nh) && nh==88);
    assert(!hf_grid_step(0,0,HF_GRID_BAND_NEXT,&nb,NULL) && nb==77);
    assert(!hf_grid_step(0,0,HF_GRID_BAND_NEXT,&nb,&nb) && nb==77);
    puts("HF grid: boundaries, 192 picks, 768 reversible navigation steps and invalid inputs passed.");
}
