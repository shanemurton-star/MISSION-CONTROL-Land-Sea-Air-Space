#define _DARWIN_C_SOURCE 1
#include "aircraft_year_store.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static ah_record_t rec(int64_t at){ah_record_t r={.flags=AH_POSITION|AH_AGE|AH_TIME_ESTIMATED,.latitude=42.5,.longitude=-83.2,.received_utc=at,.observed_utc=at-15,.position_age=15,.source=AY_SOURCE};memcpy(r.hex,"AB12EF",7);strcpy(r.provider,"ADSB.LOL WATCH");return r;}
int main(void){
 char root[]="/tmp/mc-year-XXXXXX";assert(mkdtemp(root));int64_t day=21000;ay_store_t s;assert(ay_open(&s,root,"AB12EF",day*86400,false)==AH_EMPTY&&!s.directory[0]);assert(ay_open(&s,root,"../xxx",day*86400,true)==AH_INVALID);assert(ay_open(&s,root,"AB12EF",0,true)==AH_INVALID);
 assert(ay_open(&s,root,"ab12ef",day*86400,true)==AH_EMPTY);
 for(unsigned i=0;i<48;i++){ah_record_t r=rec(day*86400+i*1800+20);assert(ay_append(&s,&r,100000000)==AH_OK);assert(s.total==i+1);r.received_utc+=100;assert(ay_append(&s,&r,100000000)==AH_OK&&s.total==i+1);}
 ah_record_t rows[AH_PAGE_SIZE];size_t count;assert(ay_page(&s,0,rows,&count)==AH_OK&&count==6&&rows[0].received_utc==day*86400+47*1800+20);assert(ay_page(&s,7,rows,&count)==AH_OK&&count==6);assert(ay_page(&s,8,rows,&count)==AH_EMPTY&&count==0);assert(ay_page(&s,UINT32_MAX,rows,&count)==AH_EMPTY);
 char path[512];snprintf(path,sizeof(path),"%s/day-%lld.v1",s.directory,(long long)day);FILE *f=fopen(path,"ab");assert(f);fwrite("tail",1,4,f);fclose(f);assert(ay_open(&s,root,"AB12EF",day*86400+86399,false)==AH_OK&&s.total==48);
 // A valid prefix survives a corrupt final observation and can be repaired.
 f=fopen(path,"r+b");assert(f);fseek(f,47*sizeof(ah_record_t)+20,SEEK_SET);fputc(0xFF,f);fclose(f);assert(ay_open(&s,root,"AB12EF",day*86400+86399,false)==AH_OK&&s.total==47);ah_record_t repair=rec(day*86400+47*1800+20);assert(ay_append(&s,&repair,10000)==AH_OK&&s.total==48);
 // Late queue delivery across midnight still belongs to the actual receipt day.
 assert(ay_open(&s,root,"AB12EF",(day+1)*86400+60,true)==AH_OK);ah_record_t next=rec((day+1)*86400+20);assert(ay_append(&s,&next,0)==AH_FULL);assert(ay_append(&s,&next,10000)==AH_OK&&s.total==49);assert(ay_append(&s,&repair,10000)==AH_OK&&s.total==49);next=rec((day+2)*86400);assert(ay_append(&s,&next,10000)==AH_INVALID);
 next=rec((day+1)*86400+2000);next.source=1;assert(ay_append(&s,&next,10000)==AH_INVALID);next.source=AY_SOURCE;next.flags=0;assert(ay_append(&s,&next,10000)==AH_INVALID);
 for(unsigned i=2;i<365;i++){assert(ay_open(&s,root,"AB12EF",(day+i)*86400+120,true)==AH_OK);ah_record_t r=rec((day+i)*86400+120);assert(ay_append(&s,&r,100000000)==AH_OK);}
 assert(s.total==412);assert(ay_open(&s,root,"AB12EF",(day+365)*86400+120,true)==AH_OK&&s.total==364);assert(access(path,F_OK));assert(ay_page(&s,0,rows,&count)==AH_OK&&rows[0].received_utc==(day+364)*86400+120);
 // Existing detailed history and unrelated files are not retention targets.
 ah_store_t legacy;assert(ah_open(&legacy,root,"AB12EF",true)==AH_EMPTY);ah_record_t old=rec(day*86400);old.source=1;assert(ah_append(&legacy,&old,10000)==AH_OK);
 snprintf(path,sizeof(path),"%s/note.txt",s.directory);f=fopen(path,"wb");assert(f);fputs("keep",f);fclose(f);uint64_t usage=ay_usage(root,(day+730)*86400,true);assert(usage==0&&!access(path,F_OK));assert(ah_open(&legacy,root,"AB12EF",false)==AH_OK&&legacy.count==1);assert(ay_open(&s,"/nonexistent/unmounted","AB12EF",(day+730)*86400,false)==AH_EMPTY);
 puts("Year archive PASS: 48 UTC slots/day, dedupe, paging/restart, exact 365 UTC-day retention, partial/corrupt-tail recovery, midnight delivery, quota/no-card/identity validation, and preservation of detailed history/unrelated files.");
}
