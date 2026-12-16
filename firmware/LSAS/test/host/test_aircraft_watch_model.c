#include "aircraft_watch_model.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){
 aw_schedule_t s;aw_init(&s,0);char favorites[AW_MAX][9]={"ab12ef","ABCDEF","112233","445566","778899","AABBCC","DDEEFF","010203"};aw_sync(&s,favorites,8,0);assert(aw_due(&s,119999)<0&&aw_next(&s)==120000);
 uint64_t last[8]={0};unsigned checked[8]={0},total=0;
 for(uint64_t now=0;now<86400000;now+=15000){aw_sync(&s,favorites,8,now);int due=aw_due(&s,now);if(due<0)continue;if(checked[due])assert(now-last[due]>=AW_INTERVAL_MS);last[due]=now;checked[due]++;total++;aw_complete(&s,due,now);assert(aw_due(&s,now)<0);}
 assert(total==384);for(unsigned i=0;i<8;i++)assert(checked[i]==48);
 uint64_t retained=s.entries[0].due;char reordered[8][9];for(unsigned i=0;i<8;i++)strcpy(reordered[i],favorites[7-i]);aw_sync(&s,reordered,8,86400000);assert(!strcmp(s.entries[7].hex,"AB12EF")&&s.entries[7].due==retained);
 aw_sync(&s,NULL,0,90000000);assert(aw_next(&s)==0&&aw_due(&s,90000000)<0);
 char invalid[8][9]={"AB12EF","ab12ef","../xxx","bad","12345678","~a0001","G12345","000001"};aw_sync(&s,invalid,8,90000000);assert(!strcmp(s.entries[0].hex,"AB12EF")&&!strcmp(s.entries[1].hex,"000001")&&!s.entries[2].hex[0]);
 assert(aw_provider_delay(1800000000,1800000000000.)==0);assert(aw_provider_delay(1800000000,1799999900.)==100);assert(aw_provider_delay(1800000000,1800000030.)==0);assert(aw_provider_delay(1800000000,1800000061.)<0);assert(aw_provider_delay(1800000000,1799999699.)<0);assert(aw_provider_delay(1800000000,NAN)<0);assert(aw_provider_delay(0,1800000000000.)<0);
 aw_api_budget_t budget={0};int64_t now=1796832000;for(unsigned i=0;i<100;i++)assert(aw_api_take(&budget,now,AW_API_REGIONAL,8));assert(!aw_api_take(&budget,now,AW_API_REGIONAL,8));for(unsigned i=0;i<16;i++)assert(aw_api_take(&budget,now,AW_API_MANUAL,8));for(unsigned i=0;i<384;i++)assert(aw_api_take(&budget,now,AW_API_WATCH,8));assert(!aw_api_take(&budget,now,AW_API_WATCH,8));assert(!aw_api_take(&budget,now-86400,AW_API_WATCH,8));assert(aw_api_take(&budget,now+86400,AW_API_REGIONAL,8)&&budget.total==1);
 puts("Fleet schedule and 500-call budget PASS: all 8 favorites every 30 min across 24 hours, startup delay, pacing, reorder/removed/new/invalid/duplicate IDs, provider seconds/ms and stale/future clock rejection.");
}
