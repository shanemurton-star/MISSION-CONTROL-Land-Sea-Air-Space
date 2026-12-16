"""Replay the recorded public POTA JSON through actual production adapter code."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2]
def functions(path,names):
 s=(root/path).read_text();out=[]
 for name in names:
  m=re.search(r'^(?:static )?[^\n;{}]*\b'+name+r'\([^;{}]*?\)\s*\{',s,re.M);assert m,name
  i=s.index('{',m.start())+1;depth=1
  while depth:
   depth+=(s[i]=='{')-(s[i]=='}');i+=1
  out.append(s[m.start():i])
 return '\n'.join(out)
pre=r'''
#include "spotting_model.h"
#include "pota_service.h"
#include "cJSON.h"
#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <time.h>
#define pdTRUE 1
#define ESP_ERR_NOT_FOUND 0x105
static unsigned queue_drops;
static atomic_uint pota_batch_revision,pota_batch_count;
static atomic_bool pota_batch_empty;
static atomic_llong pota_batch_utc;
static void *ingest=(void*)1;
static sp_report_t records[64];static unsigned queued;
static int xQueueSend(void *q,const void *p,int wait){assert(q==ingest&&wait==0);if(queued==64)return 0;records[queued++]=*(const sp_report_t*)p;return 1;}
static float distance_miles(double lat,double lon){return fabs(lat)+fabs(lon);}
static float bearing_degrees(double lat,double lon){(void)lat;(void)lon;return 0;}
'''
# queue_drops is atomic in firmware; use the same type for the replay.
pre=pre.replace('static unsigned queue_drops;','static atomic_uint queue_drops;')
body=r'''
int main(int argc,char **argv){assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);char *json=calloc(n+1,1);assert(json);fread(json,1,n,f);fclose(f);pota_snapshot_t snapshot={0};assert(parse_feed(json,n,&snapshot)==ESP_OK);assert(queued>snapshot.spot_count&&snapshot.spot_count==32);assert(records[0].provider_id==60780330&&records[0].hz==14062000&&records[0].mode==SP_CW&&records[0].event_utc==sp_iso_utc("2026-11-14T01:22:52Z")&&(records[0].flags&SP_PARK));for(unsigned i=0;i<queued;i++)assert(records[i].flags&SP_BASELINE);unsigned original=queued;
 const char *one="[{\"activator\":\"K8ABC\",\"reference\":\"US-TEST\",\"frequency\":\"14210\",\"mode\":\"SSB\",\"spotTime\":\"2026-11-14T01:22:52\",\"latitude\":\"junk\",\"longitude\":-83}]";char *copy=strdup(one);queued=0;memset(&snapshot,0,sizeof(snapshot));parse_feed(copy,strlen(copy),&snapshot);assert(queued==1&&!(records[0].flags&SP_PARK)&&records[0].mode==SP_SSB);free(copy);
 spotting_service_pota("K8ABC","W3LPL","14024","CW","US-TEST","missing time","",1,NAN,NAN);assert(queued==2&&!(records[1].flags&SP_EVENT));
 queued=0;atomic_store(&queue_drops,0);for(unsigned i=0;i<100;i++)spotting_service_pota("K8ABC","W3LPL","14024","CW","US-TEST","burst","2026-11-14T01:22:52Z",i+1,42,-83);assert(queued==64&&atomic_load(&queue_drops)==36);
 char empty[]=" [ \n ] ";parse_feed(empty,strlen(empty),&snapshot);assert(atomic_load(&pota_batch_empty)&&atomic_load(&pota_batch_count)==0);
 free(json);printf("Spotting recorded-source PASS: %u real provider events before nearest-32 eviction, original ID/UTC/CW/Hz/park metadata, SSB, invalid coordinates, missing time, 64 queue slots + 36 counted drops, valid-empty.\n",original);}
'''
source=root/'build/spotting/source-replay.c';source.write_text(pre+functions('main/spotting_service.c',['spotting_service_pota','spotting_service_pota_batch'])+functions('main/pota_service.c',['copy_json_text','json_number','insert_nearest','spotting_coordinate','spotting_provider_id','parse_feed'])+body)
cjson=root/'managed_components/espressif__cjson/cJSON';binary=source.with_suffix('')
subprocess.run(['cc','-std=c11','-D_GNU_SOURCE','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',str(root/'main'),'-I',str(root/'test/host'),'-I',str(cjson),str(source),str(root/'main/spotting_model.c'),str(cjson/'cJSON.c'),'-lm','-o',str(binary)],check=True)
subprocess.run([str(binary),str(root/'build/spotting/pota-live.json')],check=True)
