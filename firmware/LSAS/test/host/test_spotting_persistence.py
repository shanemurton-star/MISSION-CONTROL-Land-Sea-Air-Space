"""Exercise the actual service persistence/migration functions with faulting storage.
No firmware replacement code: balanced-function extraction from the current service.
"""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
src=(root/'main/spotting_service.c').read_text()
def function(name):
    import re
    m=re.search(r'^static [^\n]*\b'+name+r'\([^;]*?\)\s*\{',src,re.M)
    assert m,name
    start=m.start(); at=src.index('{',m.start()); depth=1; i=at+1
    while depth:
        if src[i]=='{':depth+=1
        elif src[i]=='}':depth-=1
        i+=1
    return src[start:i]
prefix=r'''
#include "spotting_model.h"
#include "spotting_codec.h"
#include "ham_alerts.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_FAIL -1
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
#define heap_caps_malloc(n,c) malloc(n)
typedef int nvs_handle_t;
static struct {uint8_t data[SP_RULE_BYTES];size_t n;} slots[2],sd[2];
static sp_model_t store,*model=&store;
static sp_config_t config;
static bool ready,readonly,history_readonly,history_available,external;
static _Atomic int save_error;
static uint32_t generation,history_generation;
static char message[128];
static ham_alert_config_t legacy;
static int failure;
static uint64_t fake_ms=100000;
static uint64_t ms(void){return fake_ms;}
static int nvs_open(const char *name,int mode,nvs_handle_t *h){assert(!strcmp(name,"spotting"));(void)mode;*h=1;return 0;}
static void nvs_close(int h){(void)h;}
static int nvs_get_blob(int h,const char *key,void *p,size_t *n){(void)h;unsigned i=!strcmp(key,"watch_b");if(!slots[i].n)return ESP_ERR_NVS_NOT_FOUND;if(!p){*n=slots[i].n;return 0;}if(*n<slots[i].n)return -1;memcpy(p,slots[i].data,slots[i].n);*n=slots[i].n;if(failure==3)((uint8_t*)p)[0]^=1;return 0;}
static int nvs_set_blob(int h,const char *key,const void *p,size_t n){(void)h;if(failure==1)return -1;unsigned i=!strcmp(key,"watch_b");assert(n<=SP_RULE_BYTES);memcpy(slots[i].data,p,n);slots[i].n=n;return 0;}
static int nvs_commit(int h){(void)h;return failure==2?-1:0;}
static bool ham_alert_service_legacy_ready(ham_alert_config_t *c){*c=legacy;return true;}
static void ham_alert_service_external_watches(bool value){external=value;}
static bool valid_config(const sp_config_t *c){return c->port&&c->host[0];}
static int sd_storage_blob_size(const char *path,size_t *n){unsigned i=strstr(path,"_b.")!=NULL;if(!sd[i].n)return -1;*n=sd[i].n;return 0;}
static int sd_storage_read_blob(const char *path,void *p,size_t n){unsigned i=strstr(path,"_b.")!=NULL;memcpy(p,sd[i].data,n);return 0;}
static void reset(bool erase){memset(model,0,sizeof(*model));ready=readonly=history_readonly=history_available=external=false;generation=history_generation=0;save_error=0;failure=0;fake_ms+=31000;memset(&config,0,sizeof(config));config.port=7300;strcpy(config.host,"dxc.hamserve.uk");strcpy(config.login,"KF8EFV-12");if(erase){memset(slots,0,sizeof(slots));memset(sd,0,sizeof(sd));}strcpy(message,"");}
'''
body=r'''
int main(void){uint8_t bytes[SP_HISTORY_BYTES];sp_model_t *scratch=calloc(1,sizeof(*scratch));assert(scratch);
 legacy=(ham_alert_config_t){.rules=1U<<HAM_ALERT_WATCHED,.bands=0x7ff,.modes=255,.cooldown_seconds=600,.quiet_hours=true,.quiet_start=22,.quiet_end=7,.sound=false};strcpy(legacy.watched_call,"KF8EFV/P");ham_alert_config_t original=legacy;
 reset(true);load_rules(bytes,scratch);assert(!ready&&!readonly);migrate(bytes);assert(ready&&external&&model->watch_count==1&&generation==1);assert(!memcmp(&legacy,&original,sizeof(legacy)));sp_watch_t *w=model->watches;assert(w->enabled&&w->notify&&!w->sound&&w->sources==SP_PSK_SOURCE&&!w->base&&(w->modes&(1U<<SP_OTHER))&&!(w->modes&(1U<<SP_SSB)));
 uint32_t id=w->id;reset(false);load_rules(bytes,scratch);assert(ready&&external&&model->watch_count==1&&model->watches[0].id==id);migrate(bytes);assert(model->watch_count==1);
 // Failed save must not transfer ownership or mutate the legacy blob.
 reset(true);failure=1;migrate(bytes);assert(!ready&&!external&&!model->watch_count&&!memcmp(&legacy,&original,sizeof(legacy)));failure=0;fake_ms+=31000;migrate(bytes);assert(ready&&external);
 // Read-back mismatch must not mark migration complete.
 reset(true);failure=3;migrate(bytes);assert(!ready&&!external);reset(true);
 slots[0].n=18;memset(slots[0].data,0xff,18);load_rules(bytes,scratch);assert(readonly&&!ready&&!external);migrate(bytes);assert(!model->watch_count&&slots[0].n==18);
 // Unknown schema is retained, never replaced by migration.
 reset(true);migrate(bytes);assert(ready);slots[0].data[4]=2;reset(false);load_rules(bytes,scratch);assert(readonly&&!ready);migrate(bytes);assert(slots[0].data[4]==2);
 // A corrupted newer slot falls back to the older valid slot.
 reset(true);migrate(bytes);assert(ready);assert(save_rules(bytes));slots[1].data[slots[1].n-1]^=1;reset(false);load_rules(bytes,scratch);assert(ready&&generation==1&&model->watch_count==1);
 reset(true);history_load(bytes,scratch);assert(!history_available);sp_report_t p={.source=SP_CLUSTER,.mode=SP_CW,.band=5,.hz=14024000,.flags=SP_EVENT,.event_utc=1794009600,.received_utc=1794009601,.call="K1TEST",.reporter="W3LPL"};p.id=sp_identity(&p);sp_evidence_add(model,1,123,&p);sd[0].n=sp_history_encode(sd[0].data,sizeof(sd[0].data),model,7);assert(sd[0].n);reset(false);history_load(bytes,scratch);assert(history_available&&history_generation==7&&sp_evidence_find(model,123,&p)&&(p.flags&SP_CACHED));sd[0].data[sd[0].n-1]^=1;reset(false);history_load(bytes,scratch);assert(!history_available);sd[0].data[4]=2;reset(false);history_load(bytes,scratch);assert(history_readonly&&!history_available);
 free(scratch);puts("Spotting persistence PASS: actual NVS migration/read-back/reboot/failure/CRC/schema/fallback functions, preserved legacy masks/settings, SD absent/corrupt/unknown and cached evidence.");}
'''
out=root/'build/spotting/persistence-test.c';out.write_text(prefix+'\n'.join(function(n) for n in ['read_nvs','save_rules','load_rules','migrate','history_load'])+body)
binary=out.with_suffix('')
subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',str(root/'main'),'-I',str(root/'test/host'),str(out),str(root/'main/spotting_model.c'),str(root/'main/spotting_codec.c'),'-lm','-o',str(binary)],check=True)
subprocess.run([str(binary)],check=True)
