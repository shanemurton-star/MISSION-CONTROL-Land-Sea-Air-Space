"""Test actual shared-alert queue API and worker handling with bounded RTOS stubs."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2];src=(root/'main/ham_alert_service.c').read_text()
def fn(name):
 m=re.search(r'^(?:static )?[^\n;{}]*\b'+name+r'\([^;{}]*?\)\s*\{',src,re.M);assert m,name
 i=src.index('{',m.start())+1;depth=1
 while depth:depth+=(src[i]=='{')-(src[i]=='}');i+=1
 return src[m.start():i]
pre=r'''
#include "ham_alert_service.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define pdTRUE 1
static time_t fake_now;
#define time(ptr) fake_now
static int64_t monotonic_ms=100000;
static int64_t esp_timer_get_time(void){return monotonic_ms*1000;}
static ham_alert_result_t latest;
static unsigned locks,sounds;
static void take(void){locks++;}
static void give(void){}
static void audio_alert_play_horn(void){sounds++;}
static bool dirty,worker_started=true;
static int64_t last_sound_ms=-60000;
static uint32_t notification_revision;
static ham_alert_t notification;
static bool notification_muted;
typedef struct {ham_alert_t event;bool sound,pota;}spot_job_t;
static void *spot_queue=(void*)1;
static spot_job_t jobs[16];static unsigned count;
static atomic_uint spot_queue_drops;
static int xQueueSend(void *q,const void *p,int wait){assert(q==spot_queue&&!wait);if(count==16)return 0;jobs[count++]=*(const spot_job_t*)p;return 1;}
'''
body=r'''
int main(void){setenv("TZ","UTC",1);tzset();ham_alert_defaults(&latest.state.config);latest.state.config.sound=true;fake_now=spare;unsigned begin=locks;
 assert(ham_alert_service_spot(123,"K8ABC","Cluster / W3LPL","20m","SSB",fake_now,true));assert(locks==begin&&!latest.state.count&&count==1);process_spot(jobs);count=0;assert(latest.state.count==1&&notification_revision==1&&notification_muted&&!sounds&&dirty);
 // Duplicate dismissed evidence stays dismissed through the same queue.
 latest.state.entries[0].read=latest.state.entries[0].dismissed=true;assert(ham_alert_service_spot(123,"K8ABC","Cluster / W3LPL","20m","SSB",fake_now,true));process_spot(jobs);count=0;assert(latest.state.entries[0].dismissed&&notification_revision==1);
 fake_now+=12*3600;monotonic_ms+=12*3600000;assert(ham_alert_service_spot(124,"K8ABC","Cluster","40m","CW",fake_now,true));process_spot(jobs);count=0;assert(!notification_muted&&sounds==1&&notification_revision==2);
 assert(ham_alert_service_spot(125,"K8ABC","Cluster","15m","CW",fake_now,true));process_spot(jobs);count=0;assert(sounds==1&&notification_revision==3);
 // Quiet sound is optional per watch even while global sound is enabled.
 monotonic_ms+=61000;assert(ham_alert_service_spot(126,"K8ABC","Cluster","10m","CW",fake_now,false));process_spot(jobs);count=0;assert(sounds==1);
 begin=locks;for(unsigned i=0;i<16;i++)assert(ham_alert_service_spot(1000+i,"W1TEST","burst","20m","FT8",fake_now,false));assert(!ham_alert_service_spot(2000,"W1TEST","overflow","20m","FT8",fake_now,false)&&atomic_load(&spot_queue_drops)==1&&locks==begin);for(unsigned i=0;i<count;i++)process_spot(jobs+i);count=0;assert(latest.state.count==16);
 latest.state.config.rules=1U<<HAM_ALERT_POTA;ham_alert_service_pota_event("W1PARK","US-1234","40m","CW",fake_now-600);assert(count==1);uint32_t before=latest.state.revision;process_spot(jobs);count=0;assert(latest.state.revision==before);
 puts("Spotting shared-alert worker PASS: nonblocking bounded enqueue, quiet-hour inbox/no toast/no sound, dismissed duplicates, global/per-watch audio and 60-second limit, overflow counters, stale POTA rejected.");}
'''.replace('spare','1794009600+23*3600')
source=root/'build/spotting/alert-worker-test.c';source.write_text(pre+'\n'.join(fn(n) for n in ['sound_due','process_spot','ham_alert_service_spot','ham_alert_service_pota_event'])+body)
binary=source.with_suffix('');subprocess.run(['cc','-std=c11','-D_GNU_SOURCE','-fsanitize=address,undefined','-I',str(root/'main'),'-I',str(root/'test/host'),str(source),str(root/'main/ham_alerts.c'),str(root/'main/ham_contact.c'),'-lm','-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
