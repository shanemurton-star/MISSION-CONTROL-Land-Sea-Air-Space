#include "waterway_assets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=n>>(i*8);}
int main(void){uint8_t b[32]={0};put(b,0x31504d57);put(b+4,1);put(b+8,2);put(b+12,1);put(b+16,1);b[28]=0x10;b[29]=0x27;uint32_t h=2166136261U;for(unsigned i=24;i<32;i++)h=(h^b[i])*16777619U;put(b+20,h);assert(waterway_asset_valid(b,sizeof(b),2));assert(!waterway_asset_valid(b,31,2));assert(!waterway_asset_valid(b,sizeof(b),1));b[27]^=1;assert(!waterway_asset_valid(b,sizeof(b),2));b[27]^=1;put(b+16,2049);assert(!waterway_asset_valid(b,sizeof(b),2));for(unsigned i=0;i<5;i++){const waterway_geography_t *g=waterway_asset_get(i);assert(g&&g->count&&g->south<g->north&&g->west<g->east&&strstr(waterway_asset_source(i),"coarse"));for(unsigned n=0;n<g->count;n++)for(unsigned c=0;c<4;c++)assert(g->segments[n][c]>=0&&g->segments[n][c]<=10000);}assert(!waterway_asset_get(5));puts("Waterway asset PASS: checksum, region/projection identity, size/cap, corruption, all five fallback extents and normalized source geometry.");}
