"""Compile the production official-list/QRZ join adapter; no network or credentials."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
s=(root/'main/pota_dx_service.c').read_text();adapter=s[s.index('static void park_view('):s.index('static void build(')]
runner=r'''
#include "pota_dx.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define alloc(n,s) calloc(n,s)
#define ESP_OK 0
static char rootdir[512];static bool unavailable;
typedef struct {struct {unsigned schema_version,hunter_parks,activator_parks;char callsign[20];}snapshot;}pota_profile_result_t;
static bool pota_service_copy_profile(pota_profile_result_t*p){p->snapshot.schema_version=1;p->snapshot.hunter_parks=394;strcpy(p->snapshot.callsign,"KF8EFV");return true;}
static int sd_storage_acquire(unsigned ms,const char**p){(void)ms;*p=rootdir;return unavailable?1:0;}
static void sd_storage_release(void){}
'''+adapter+r'''
int main(void){char temp[]="/tmp/pota-official-join-XXXXXX";assert(mkdtemp(temp));snprintf(rootdir,sizeof(rootdir),"%s",temp);char cmd[700];snprintf(cmd,sizeof(cmd),"mkdir -p %s/pota/history",temp);assert(!system(cmd));char dir[600];snprintf(dir,sizeof(dir),"%s/pota/history",temp);
 FILE*f=tmpfile();assert(f);for(unsigned i=0;i<248;i++)fprintf(f,"<STATION_CALLSIGN:6>KF8EFV<CALL:5>W1ABC<QSO_DATE:8>20261201<TIME_ON:4>0137<POTA_REF:7>US-%04u<EOR>",i+1);rewind(f);ph_import_report_t report;char error[160];assert(ph_import(dir,"KF8EFV",PH_QRZ,f,1800000000,&report,error,sizeof(error)));fclose(f);assert(report.parks==248);
 pd_snapshot_t snapshot={.role=PH_HUNTED,.parks=394,.entities=1,.updated=1800000000,.qsos=394};strcpy(snapshot.station,"KF8EFV");strcpy(snapshot.entity[0].name,"United States");snapshot.park=calloc(394,sizeof(*snapshot.park));for(unsigned i=0;i<394;i++){snprintf(snapshot.park[i].reference,PH_REF,"US-%04u",i+1);snapshot.park[i].qsos=1;snapshot.park[i].metadata_available=true;}
 pd_query_t query={.role=PH_HUNTED,.park_mode=true,.park_query={.source=PH_POTA_ACCOUNT,.metric=9,.role=PH_HUNTED}};strcpy(query.station,"KF8EFV");strcpy(query.park_query.station,"KF8EFV");strcpy(query.park_query.selected,"US-0001");pd_view_t status={0};ph_view_t*v=calloc(1,sizeof(*v));assert(v);park_view(&snapshot,&query,&status,v);assert(v->parks==394&&v->official_total==394&&!v->partial&&v->contact_total==0&&v->contact_count==0&&v->summary_only&&v->selected.first==0&&v->selected.last==0);
 strcpy(query.park_query.selected,"US-0394");park_view(&snapshot,&query,&status,v);assert(v->parks==394&&v->official_total==394&&v->contact_total==0&&v->summary_only&&!strcmp(v->selected.reference,"US-0394"));
 snapshot.parks=393;park_view(&snapshot,&query,&status,v);assert(v->official_total==394&&v->parks==393&&v->partial&&strstr(v->message,"totals differ"));snapshot.parks=394;
 unavailable=true;park_view(&snapshot,&query,&status,v);assert(v->parks==394&&v->contact_total==0&&v->summary_only);unavailable=false;
 status.failed=true;strcpy(status.message,"Provider failed; saved data retained");park_view(&snapshot,&query,&status,v);assert(v->parks==394&&v->failed&&strstr(v->message,"Provider failed"));
 free(v);pd_clear(&snapshot);puts("PASS: actual service adapter uses 394 official parks independently of 248 QRZ parks; no individual QSO joins or dates, truthful total discrepancy and provider errors; ASan/UBSan");}
'''
with tempfile.TemporaryDirectory(prefix='pota-official-service-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(runner)
 subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(root/'main'),'-I'+str(root/'managed_components/espressif__cjson/cJSON'),str(p/'test.c'),*[str(root/f) for f in ['main/pota_dx.c','main/pota_history.c','main/pota_catalogue.c','main/pota_park_metadata.c','managed_components/espressif__cjson/cJSON/cJSON.c']],'-lm','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
