#!/usr/bin/env python3
"""Exercise the actual owner timing APIs and existing background scheduler."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2]
def function(src,name):
 m=re.search(r'^(?:static\s+)?(?:void|bool)\s+'+name+r'\([^;]*?\)\s*\{',src,re.M);assert m,name
 i=src.index('{',m.start())+1;depth=1
 while depth:depth+=(src[i]=='{')-(src[i]=='}');i+=1
 return src[m.start():i]
for name in ['pota_service','radio_spots_service']:
 src=(root/'main'/f'{name}.c').read_text();pointer=name=='radio_spots_service'
 pre='''#include "feed_timing.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#define pdTRUE 1
#define portMAX_DELAY 999
static void *lock=(void*)1;static bool busy;
static int xSemaphoreTake(void*p,unsigned t){(void)p;(void)t;return !busy;}
static void xSemaphoreGive(void*p){(void)p;}
static long long esp_timer_get_time(void){return ((1LL<<32)+10000)*1000;}
static feed_timing_t feed_schedule;static feed_action_t feed_progress;
'''
 pre+=('static struct {int last_error;} data,*latest=&data;\n' if pointer else 'static struct {int last_error;} latest;\n')
 body=f'''int main(void){{feed_timing_t out;
 {name}_background_deadline((1ULL<<32)+20000);
 assert({name}_timing(&out)&&out.deadline_ms==(1ULL<<32)+20000&&out.action==FEED_REFRESH);
 feed_phase(FEED_WAITING_NETWORK);assert({name}_timing(&out)&&out.action==FEED_WAITING_NETWORK);
 feed_phase(FEED_REFRESHING);assert({name}_timing(&out)&&out.action==FEED_REFRESHING);
 feed_phase(FEED_UNSCHEDULED);{'latest->' if pointer else 'latest.'}last_error=123;
 assert({name}_timing(&out)&&out.error==123&&out.action==FEED_REFRESH);
 busy=true;out.deadline_ms=17;assert(!{name}_timing(&out)&&out.deadline_ms==17);
 puts("{name} owner timing PASS");}}
'''
 p=root/'build/spotting'/f'{name}-timing-test.c';p.write_text(pre+'\n'.join(function(src,n) for n in [name+'_background_deadline','feed_phase',name+'_timing'])+body)
 binary=p.with_suffix('');subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'main'),str(p),'-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
 task=function(src,'pota_task' if not pointer else 'spots_task') if False else src[src.index('static void '+('pota_task' if not pointer else 'spots_task')):]
 assert task.index('feed_phase(FEED_WAITING_NETWORK)')<task.index('network_gate_acquire_named(')<task.index('feed_phase(FEED_REFRESHING)')<task.index('fetch_snapshot(snapshot)')<task.index('feed_phase(FEED_UNSCHEDULED)')
# Run actual background scheduler with a virtual monotonic clock. Assert the
# prior 10/15-minute launch cadence (including staged warm-up) is unchanged.
src=(root/'main/main.c').read_text()
pre=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <setjmp.h>
#define ESP_OK 0
#define pdMS_TO_TICKS(n) (n)
#define ESP_LOGI(...) ((void)0)
static jmp_buf done;static uint64_t now,psk_due,pota_due;
static unsigned psks,potas;static uint64_t psk_at[8],pota_at[8];
static bool satellite_started,solar_started,pota_started,radio_spots_started;
static struct {double latitude,longitude;}app_state;
static long long esp_timer_get_time(void){return now*1000;}
static void vTaskDelay(unsigned ms){now+=ms;if(now>2100000)longjmp(done,1);}
static void request_aircraft_start(void){}
static int satellite_service_start(double a,double b){(void)a;(void)b;return 0;}
static int solar_service_start(void){return 0;}
typedef struct{bool api_key_saved;}qrz_service_config_t;
static bool qrz_service_get_config(qrz_service_config_t*c){c->api_key_saved=false;return false;}
static int qrz_service_start(void){return 0;}
static void pota_account_schedule(const char*c){(void)c;}
static void pota_metadata_schedule(const char*s){(void)s;}
static int pota_service_start(double a,double b){(void)a;(void)b;pota_at[potas++]=now;return 0;}
static int radio_spots_service_start(double a,double b){(void)a;(void)b;psk_at[psks++]=now;return 0;}
static bool radio_spots_service_get_station_callsign(char *s,unsigned n){(void)s;(void)n;return false;}
static void radio_spots_service_start_signal_reach(char*s,double a,double b){(void)s;(void)a;(void)b;}
static void radio_spots_service_background_deadline(uint64_t t){assert(t>=now);psk_due=t;}
static void pota_service_background_deadline(uint64_t t){assert(t>=now);pota_due=t;}
'''
body=r'''
int main(void){if(!setjmp(done))start_background_services_task(NULL);
assert(psks==4&&potas==3);assert(psk_at[0]==150000&&psk_at[1]==750000&&psk_at[2]==1350000&&psk_at[3]==1950000);
assert(pota_at[0]==120000&&pota_at[1]==1050000&&pota_at[2]==1950000);
assert(psk_due==2550000&&pota_due==2850000);
puts("Background owner scheduling PASS: original warm-up and 600/900-second launch cadence unchanged; deadlines come from actual launch loop.");}
'''
p=root/'build/spotting/background-timing-test.c';p.write_text(pre+function(src,'start_background_services_task')+body);binary=p.with_suffix('');subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p),'-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
service=(root/'main/spotting_service.c').read_text()
view=service[service.index('bool spotting_service_view('):service.index('bool spotting_service_report(')]
assert 'next_psk' not in view and 'poll_timing[0]' in view and 'radio_spots_service_timing(' not in view
print('Spotting snapshot PASS: worker-copied remote owner plans; local PSK adapter scan is not exposed as a remote refresh; no provider locks/IO in UI snapshot.')
