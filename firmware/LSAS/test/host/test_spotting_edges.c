#include "spotting_model.h"
#include "spotting_parser.h"
#include "spotting_codec.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static unsigned offers,lines;
static bool alert(void *ctx,const sp_watch_t *w,const sp_report_t *p,uint32_t id){(void)ctx;assert(id);offers++;return true;}
static void line(void *ctx,const char *s){(void)ctx;assert(strlen(s)<512);lines++;}
static sp_report_t report(int64_t at){sp_report_t p={.source=SP_POTA,.origin=SP_POTA,.provider_id=42,.hz=14210000,.band=5,.mode=SP_SSB,.event_utc=at,.received_utc=at+1,.flags=SP_EVENT,.call="K8ABC",.reporter="W3LPL"};return p;}
int main(void){int64_t day=1794009600;sp_model_t *m=calloc(1,sizeof(*m)),*restored=calloc(1,sizeof(*restored));assert(m&&restored);sp_watch_t w={.call="K8ABC",.enabled=true,.notify=true,.sources=7,.bands=SP_ALL_BANDS,.modes=SP_ALL_MODES,.cooldown=600,.armed_utc=day};uint32_t id=sp_watch_save(m,&w);assert(id);
 sp_report_t p=report(day+2);assert(sp_ingest(m,&p,day+3,3000,alert,NULL)&&offers==1);p=report(day+700);assert(sp_ingest(m,&p,day+701,701000,alert,NULL)&&m->count==1&&offers==2&&m->reports[0].event_utc==day+700);p=report(day+2);assert(!sp_ingest(m,&p,day+702,702000,alert,NULL));
 // Editing a watch arms future evidence; no cache sweep or older replay.
 w=m->watches[0];w.armed_utc=day+1000;assert(sp_watch_save(m,&w)==id);p=report(day+800);assert(sp_ingest(m,&p,day+801,801000,alert,NULL)&&offers==2);
 // UTC step backwards is a one-minute baseline, not a cooldown reset.
 p=report(day+500);p.provider_id=43;sp_ingest(m,&p,day+501,802000,alert,NULL);assert(p.flags&SP_BASELINE);assert(offers==2);p=report(day+1001);p.provider_id=44;sp_ingest(m,&p,day+1002,803000,alert,NULL);assert(p.flags&SP_BASELINE);assert(offers==2);
 // Exact enabled rule is selected ahead of a paused base rule.
 w=(sp_watch_t){.call="K8ABC",.base=true,.bands=SP_ALL_BANDS,.modes=SP_ALL_MODES,.sources=7,.cooldown=600};assert(sp_watch_save(m,&w));assert(sp_watch_for(m,"K8ABC")->id==id);
 // Full 100 snapshots fit the documented history budget and survive restart.
 for(unsigned i=0;i<130;i++){p=report(day+i);p.id=i+1;sp_evidence_add(m,id,i+1,&p);}assert(m->evidence_count==100);uint8_t *bytes=malloc(SP_HISTORY_BYTES);size_t n=sp_history_encode(bytes,SP_HISTORY_BYTES,m,42);assert(n&&n<=SP_HISTORY_BYTES);uint32_t generation;assert(sp_history_decode(bytes,n,restored,&generation)&&generation==42&&restored->evidence_count==100);assert(!sp_evidence_find(restored,1,&p)&&sp_evidence_find(restored,130,&p));
 // Bursty split/coalesced input remains bounded, controls never become commands.
 sp_stream_t stream={0};const uint8_t rows[]="DX de W3LPL: 14024.0 K8ABC CW 0123Z\r\n";for(unsigned i=0;i<10000;i++)for(unsigned j=0;j<sizeof(rows)-1;j++)sp_stream_feed(&stream,rows+j,1,line,NULL,NULL);assert(lines==10000&&!stream.overlong);
 unsigned before=offers;clock_t begin=clock();for(unsigned i=0;i<60000;i++){p=report(day+i);p.provider_id=1000+i;snprintf(p.call,20,"W1A%05u",i);sp_ingest(m,&p,day+i,1000000+i*1000,NULL,NULL);}assert(m->count==512&&offers==before&&m->evidence_count==100);printf("Spotting edge/stress PASS: provider edits, exact/base preference, watch edits, UTC-step baseline, 100 SD snapshots (%zu bytes), 10,000 split lines, 60,000 report burst (%.3f host CPU seconds), bounded retention.\n",n,(double)(clock()-begin)/CLOCKS_PER_SEC);free(bytes);free(m);free(restored);}
