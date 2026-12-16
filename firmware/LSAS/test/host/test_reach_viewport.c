#include "reach_viewport.h"
#include <assert.h>
#include <stdio.h>
int main(void){reach_viewport_t v;reach_viewport_reset(&v);int x,y;
 assert(reach_viewport_project(&v,90,-180,&x,&y)&&x==0&&y==0);assert(reach_viewport_project(&v,-90,180,&x,&y)&&x==575&&y==287);
 for(int z=1;z<=4;z*=2){reach_viewport_zoom(&v,z,287.5,143.5);for(int i=0;i<1000;i++){float lat=-90+i*.18f,lon=-180+i*.36f,a,b;reach_viewport_project(&v,lat,lon,&x,&y);reach_viewport_inverse(&v,x,y,&a,&b);assert(fabsf(a-lon)<.32f&&fabsf(b-lat)<.32f);}}
 reach_viewport_reset(&v);reach_viewport_zoom(&v,2,144,72);float a,b;reach_viewport_inverse(&v,144,72,&a,&b);assert(fabsf(a-(-89.84348f))<.01f);
 reach_viewport_pan(&v,100000,-100000);reach_viewport_clamp(&v);assert(v.x>=143.75&&v.y<=215.25);assert(!reach_viewport_project(&v,NAN,0,&x,&y));
 reach_viewport_reset(&v);assert(v.zoom==1&&v.x==287.5&&v.y==143.5);for(unsigned w=576;w<=634;w+=58){reach_canvas_t c=reach_canvas(w,w==634?336:288);reach_viewport_reset(&v);assert(reach_viewport_project_canvas(&v,c,90,-180,&x,&y)&&x==0&&y>=0);assert(reach_viewport_project_canvas(&v,c,-90,180,&x,&y)&&x==(int)w-1&&y<c.height);for(unsigned z=1;z<=4;z*=2){reach_viewport_zoom_canvas(&v,c,z,c.cx,c.cy);for(unsigned i=0;i<1000;i++){float lat=-89+i*.178f,lon=-179+i*.358f,a,b;assert(reach_viewport_project_canvas(&v,c,lat,lon,&x,&y));reach_viewport_inverse_canvas(&v,c,x,y,&a,&b);assert(fabsf(a-lon)<.32f&&fabsf(b-lat)<.32f);} }reach_viewport_pan_canvas(&v,c,20,-10);assert(v.zoom==4);reach_viewport_reset(&v);assert(v.x==287.5f&&v.y==143.5f);}puts("Viewport endpoints, inverse, anchor zoom, bounds and reset PASS");}
