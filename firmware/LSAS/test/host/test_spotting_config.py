"""Actual source-config command application and Save acknowledgement regression."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2];source=(root/'main/spotting_service.c').read_text()
def fn(name):
 m=re.search(r'^(?:static )?[^\n;{}]*\b'+name+r'\([^;{}]*?\)\s*\{',source,re.M);assert m,name
 i=source.index('{',m.start())+1;depth=1
 while depth:depth+=(source[i]=='{')-(source[i]=='}');i+=1
 return source[m.start():i]
pre=r'''
#include "spotting_service.h"
#include <assert.h>
#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_TIMEOUT 0x107
#define ESP_FAIL -1
#define pdTRUE 1
#define pdMS_TO_TICKS(n) (n)
typedef struct {unsigned kind;uint32_t id;sp_watch_t watch;sp_config_t config;}command_t;
static sp_config_t config;
static sp_source_status_t sources[3];
static sp_model_t storage,*model=&storage;
static bool ready=true,readonly,dirty,saving,pending,fail_save,hold_worker;
static _Atomic int save_error;
static void *mutex=(void*)1,*commands=(void*)2;
static command_t queued;
static unsigned ticks;static bool lock_busy;
static int xSemaphoreTake(void *m,unsigned wait){(void)wait;assert(m==mutex);return !lock_busy;}
static void xSemaphoreGive(void *m){assert(m==mutex);}
static int xQueueSend(void *q,const void *p,unsigned wait){assert(q==commands&&!wait);queued=*(const command_t*)p;pending=true;return 1;}
static bool apply_source_config(const sp_config_t *);
static void vTaskDelay(unsigned ms){assert(ms==10);ticks++;if(pending&&!hold_worker){apply_source_config(&queued.config);saving=true;pending=false;}else if(saving){save_error=fail_save?ESP_FAIL:ESP_OK;saving=fail_save;}}
'''
body=r'''
int main(void){config=(sp_config_t){.revision=1,.port=7300,.host="dxc.hamserve.uk",.login="KF8EFV-12",.cluster_enabled=true};sources[0].problem=SP_PROBLEM_DNS;sources[0].state=SP_ERROR;sp_config_t from_ui={.revision=0,.port=7600,.host="dx.ea7jxh.eu",.login=" kf8efv-14 ",.cluster_enabled=true,.psk_enabled=true,.pota_enabled=true};assert(spotting_service_configure(&from_ui)==ESP_OK&&sources[0].problem==SP_PROBLEM_NONE&&sources[0].state==SP_CONNECTING&&config.revision==2&&!strcmp(config.login,"KF8EFV-14")&&config.port==7600&&ticks<500);assert(spotting_service_configure(&from_ui)==ESP_OK&&config.revision==3&&ticks<500);assert(!apply_source_config(&from_ui)&&config.revision==4);fail_save=true;assert(spotting_service_configure(&from_ui)==ESP_FAIL);fail_save=false;saving=false;hold_worker=true;assert(spotting_service_configure(&from_ui)==ESP_ERR_TIMEOUT);hold_worker=false;pending=false;lock_busy=true;uint32_t before=config.revision;assert(spotting_service_configure(&from_ui)==ESP_ERR_TIMEOUT&&!pending&&config.revision==before);lock_busy=false;from_ui.port=0;assert(spotting_service_configure(&from_ui)==ESP_ERR_INVALID_ARG);assert(strstr(sources[0].scope,"dx.ea7jxh.eu:7600"));puts("Spotting source Save PASS: actual zero-revision UI commands, consecutive save acknowledgements, preserved monotonic revision, canonical callsign, no unnecessary reconnect, actual storage error, bounded timeout, validation and current endpoint attribution.");}
'''
out=root/'build/spotting/config-test.c';out.write_text(pre+'\n'.join(fn(n) for n in ['valid_config','cluster_scope','apply_source_config','post','spotting_service_configure'])+body);binary=out.with_suffix('');subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(root/'main'),'-I',str(root/'test/host'),str(out),str(root/'main/spotting_model.c'),'-lm','-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
