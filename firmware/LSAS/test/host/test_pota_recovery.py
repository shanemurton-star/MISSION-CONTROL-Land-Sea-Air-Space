"""Compile actual persistence helpers with host IO to test failure recovery."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
link=(root/'main/pota_qrz_link.c').read_text()
helpers=link[link.index('static void pending_path'):link.index('typedef struct {\n  char station[20];')]
cat=(root/'main/pota_catalogue.c').read_text()
cache=cat[cat.index('static uint32_t crc('):cat.index('typedef struct {\n  char *data;')]
public=(root/'main/pota_public_activity.c').read_text()
public_cache=public[public.index('static uint32_t crc('):public.index('typedef struct {\n  char *body;')].replace('static uint32_t crc(', 'static uint32_t public_crc(').replace('crc(', 'public_crc(').replace('public_public_crc(', 'public_crc(')
source=r'''
#include "pota_catalogue.h"
#include "pota_history.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL 1
#define ESP_ERR_INVALID_ARG 2
#define ESP_ERR_INVALID_RESPONSE 3
#define ESP_LOGI(...) ((void)0)
static char *disk;
static bool lease;
static int calls,replay_result;
static char replay_station[20];static bool replay_full;
static esp_err_t sd_storage_acquire(unsigned wait,const char **out){(void)wait;assert(!lease);lease=true;*out=disk;return ESP_OK;}
static void sd_storage_release(void){assert(lease);lease=false;}
static esp_err_t pota_qrz_link_sync(const char*s,bool full,bool records){assert(!lease&&records);snprintf(replay_station,20,"%s",s);replay_full=full;calls++;return replay_result;}
'''+helpers+r'''
#define PC_LIMIT (1024U*1024U)
'''+cache+r'''
#define LIMIT (96U*1024U)
'''+public_cache+r'''
int main(void){
 char root[]="/tmp/pota-recovery-XXXXXX";disk=mkdtemp(root);assert(disk);char path[256];snprintf(path,sizeof(path),"%s/pota",disk);assert(!mkdir(path,0700));
 assert(pota_qrz_link_retry_pending()==ESP_OK&&calls==0);
 assert(pota_qrz_link_prepare_locked(disk,"KF8EFV",true)==ESP_OK);
 replay_result=9;assert(pota_qrz_link_retry_pending()==9&&calls==1&&replay_full&&!strcmp(replay_station,"KF8EFV"));
 /* Failed local indexing must preserve the pending batch across another run. */
 assert(pota_qrz_link_retry_pending()==9&&calls==2);
 pending_path(path,sizeof(path),disk);FILE*f=fopen(path,"wb");assert(f);fputs("POTAPEND1 KF8EFV 1 0\n",f);fclose(f);
 assert(pota_qrz_link_retry_pending()==ESP_ERR_INVALID_RESPONSE&&calls==2);
 remove(path);snprintf(path,sizeof(path),"%s/pota/history",disk);
 char*buffer=calloc(PC_LIMIT,1);pota_catalogue_t catalogue;
 assert(pota_catalogue_parse("[{\"prefix\":\"US\",\"parks\":12},{\"prefix\":\"CA\",\"parks\":3}]",&catalogue));
 assert(save(path,buffer,&catalogue,10,1));
 catalogue.us=13;catalogue.totals[0]=13;assert(save(path,buffer,&catalogue,20,0));
 /* A corrupt later slot must leave the earlier CRC-verified snapshot usable. */
 char slotpath[280];snprintf(slotpath,sizeof(slotpath),"%s/catalogue-1.json",path);f=fopen(slotpath,"wb");assert(f);fputs("POTACAT1 20 2 0\n[]",f);fclose(f);
 int64_t at=0;unsigned slot=1;assert(load(path,buffer,&catalogue,&at,&slot)&&at==10&&catalogue.us==12);
 /* The profile cache used to overwrite good bytes before checking the second CRC. */
 const char*good="{\"callsign\":\"KF8EFV\"}";assert(save_cache(path,"KF8EFV",good,10,1));
 assert(save_cache(path,"KF8EFV","bad newer payload",20,0));
 cache_path(slotpath,sizeof(slotpath),path,"KF8EFV",1);f=fopen(slotpath,"wb");assert(f);fputs("POTAPUB1 20 0 4\nbad!",f);fclose(f);
 char*result=calloc(LIMIT,1),*scratch=calloc(LIMIT,1);at=0;slot=1;
 assert(read_cache(path,"KF8EFV",result,scratch,&at,&slot)&&at==10&&!strcmp(result,good));
 free(result);free(scratch);free(buffer);puts("PASS: pending replay/scope/failure retention, corrupt marker rejection, catalogue slot fallback, profile cache fallback preserves good bytes");
}
'''
with tempfile.TemporaryDirectory(prefix='pota-recovery-') as tmp:
    p=Path(tmp);(p/'recovery.c').write_text(source)
    subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-Wno-deprecated-declarations','-fsanitize=address,undefined','-g','-I'+str(root/'main'),'-I'+str(root/'managed_components/espressif__cjson/cJSON'),str(p/'recovery.c'),str(root/'main/pota_history.c'),str(root/'main/pota_catalogue.c'),str(root/'main/pota_park_metadata.c'),str(root/'managed_components/espressif__cjson/cJSON/cJSON.c'),'-lm','-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
