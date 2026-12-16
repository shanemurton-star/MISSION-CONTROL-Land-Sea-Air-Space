"""Actual DX cache helpers: station/role/time/schema validation and failed IO."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
s=(root/'main/pota_dx_service.c').read_text();helpers=s[s.index('static void filename'):s.index('static void park_metadata')]
runner=r'''
#include "pota_dx.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define alloc(n,s) calloc(n,s)
static time_t mock_now=1800000000;
static time_t fake_time(time_t*p){if(p)*p=mock_now;return mock_now;}
#define time fake_time
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL 1
#define ESP_ERR_NO_MEM 2
#define ESP_ERR_INVALID_SIZE 3
static char*disk;static size_t disk_size;static char disk_name[96];static bool fail_io;
static esp_err_t sd_storage_blob_size(const char*n,size_t*out){if(!disk||strcmp(n,disk_name))return ESP_FAIL;*out=disk_size;return ESP_OK;}
static esp_err_t sd_storage_read_blob(const char*n,void*out,size_t size){if(fail_io||strcmp(n,disk_name)||size!=disk_size)return ESP_FAIL;memcpy(out,disk,size);return ESP_OK;}
static esp_err_t sd_storage_write_blob(const char*n,const void*in,size_t size){if(fail_io)return ESP_FAIL;free(disk);disk=malloc(size);assert(disk);memcpy(disk,in,size);disk_size=size;snprintf(disk_name,sizeof(disk_name),"%s",n);return ESP_OK;}
'''+helpers+r'''
int main(void){pd_query_t q={.role=PH_HUNTED};strcpy(q.station,"KF8EFV");time_t now=time(NULL);cJSON*data=cJSON_Parse("[{\"entity\":\"Entity Alpha\",\"reference\":\"US-0001\",\"qsos\":5}]");assert(data);assert(save_cache(&q,data,now)==ESP_OK);pd_snapshot_t*s=calloc(1,sizeof(*s));assert(s&&load_cache(&q,s)&&s->qsos==5&&!strcmp(s->station,q.station));
 pd_query_t wrong=q;strcpy(wrong.station,"W1AW");assert(!load_cache(&wrong,s));wrong=q;wrong.role=PH_ACTIVATED;assert(!load_cache(&wrong,s));
 char*good=strdup(disk);size_t good_size=disk_size;cJSON*envelope=cJSON_Parse(disk);cJSON_ReplaceItemInObject(envelope,"station",cJSON_CreateString("W1AW"));char*bad=cJSON_PrintUnformatted(envelope);free(disk);disk=bad;disk_size=strlen(disk)+1;assert(!load_cache(&q,s)&&s->qsos==5);cJSON_Delete(envelope);
 free(disk);disk=strdup(good);disk_size=good_size;envelope=cJSON_Parse(disk);cJSON_ReplaceItemInObject(envelope,"role",cJSON_CreateNumber(PH_ACTIVATED));bad=cJSON_PrintUnformatted(envelope);free(disk);disk=bad;disk_size=strlen(disk)+1;assert(!load_cache(&q,s));cJSON_Delete(envelope);
 free(disk);disk=strdup(good);disk_size=good_size;fail_io=true;assert(save_cache(&q,data,now+1)==ESP_FAIL&&!memcmp(disk,good,good_size));assert(!load_cache(&q,s));fail_io=false;
 envelope=cJSON_Parse(disk);cJSON_ReplaceItemInObject(envelope,"updated",cJSON_CreateNumber(now+301));bad=cJSON_PrintUnformatted(envelope);free(disk);disk=bad;disk_size=strlen(disk)+1;assert(!load_cache(&q,s));cJSON_Delete(envelope);
 free(disk);disk=strdup(good);disk_size=PD_MAX_BODY+1025;assert(!load_cache(&q,s));disk_size=good_size;assert(load_cache(&q,s)&&s->qsos==5);mock_now=0;assert(load_cache(&q,s)&&s->qsos==5);mock_now=now;
 pd_clear(s);free(s);free(disk);free(good);cJSON_Delete(data);puts("PASS: scoped official DX cache restore, station/role rejection, invalid timestamp/oversize rejection and failed-save retention; ASan/UBSan");}
'''
with tempfile.TemporaryDirectory(prefix='pota-dx-cache-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(runner)
 subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-Wno-deprecated-declarations','-g','-fsanitize=address,undefined','-I'+str(root/'main'),'-I'+str(root/'managed_components/espressif__cjson/cJSON'),str(p/'test.c'),*[str(root/f) for f in ['main/pota_dx.c','main/pota_history.c','main/pota_catalogue.c','main/pota_park_metadata.c','managed_components/espressif__cjson/cJSON/cJSON.c']],'-lm','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
