"""Actual POTA account client with mocked SDK transport/storage, no live credentials."""
from pathlib import Path
import tempfile,subprocess,runpy,hashlib,hmac,base64,calendar
root=Path(__file__).resolve().parents[2]
v=runpy.run_path(str(root/'test/host/test_pota_srp.py'))
proof=base64.b64encode(hmac.new(v['key'],(v['pool']+v['user']).encode()+base64.b64decode(v['block'])+b'Tue Nov 24 09:08:07 UTC 2026',hashlib.sha256).digest()).decode()
sdk=r'''
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <openssl/evp.h>
#include "cJSON.h"
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL 1
#define ESP_ERR_NO_MEM 2
#define ESP_ERR_INVALID_STATE 3
#define ESP_ERR_INVALID_SIZE 4
#define ESP_ERR_INVALID_RESPONSE 5
#define ESP_ERR_INVALID_ARG 6
#define ESP_ERR_NOT_SUPPORTED 7
#define ESP_ERR_TIMEOUT 8
#define ESP_ERR_NOT_FOUND 9
#define ESP_ERR_NVS_NOT_FOUND ESP_ERR_NOT_FOUND
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
static inline long long esp_timer_get_time(void){static long long t;return t+=1000;}
static inline const char*esp_err_to_name(int e){return e==0?"ESP_OK":e==8?"ESP_ERR_TIMEOUT":e==2?"ESP_ERR_NO_MEM":"ESP_FAIL";}
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 1000
#define pdMS_TO_TICKS(n) (n)
typedef unsigned TickType_t;
typedef int *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void){return calloc(1,sizeof(int));}
static inline int xSemaphoreTake(SemaphoreHandle_t s,unsigned t){(void)t;if(*s)return 0;*s=1;return 1;}
static inline void xSemaphoreGive(SemaphoreHandle_t s){assert(*s);*s=0;}
static inline void *heap_caps_calloc(size_t n,size_t s,unsigned cap){(void)cap;return calloc(n,s);}
static size_t mock_free=1024*1024,mock_largest=1024*1024;
static inline size_t heap_caps_get_free_size(unsigned cap){(void)cap;return mock_free;}
static inline size_t heap_caps_get_largest_free_block(unsigned cap){(void)cap;return mock_largest;}
static inline void esp_fill_random(void*p,size_t n){for(size_t i=0;i<n;i++)((unsigned char*)p)[i]=i+1;}
static inline int xTaskCreate(void(*fn)(void*),const char*name,unsigned stack,void*arg,unsigned priority,void*handle){(void)fn;(void)name;(void)stack;(void)arg;(void)priority;(void)handle;return 0;}
static inline void vTaskDelete(void*p){(void)p;}
static inline int mbedtls_base64_decode(unsigned char*out,size_t cap,size_t*used,const unsigned char*in,size_t n){if(cap<n/4*3)return -1;int r=EVP_DecodeBlock(out,in,n);if(r<0)return -1;while(n&&in[n-1]=='='){r--;n--;}*used=r;return 0;}
typedef int nvs_handle_t;
static char stored_refresh[4096],legacy_refresh[4096],stored_username[96],cached_dx[512];static unsigned writes;
static unsigned char saved_blob[4252];static size_t saved_size;static int mock_nvs_full;
typedef struct {size_t free_entries,used_entries;} nvs_stats_t;
static inline esp_err_t nvs_get_stats(const char*p,nvs_stats_t*s){assert(!strcmp(p,"pota_auth"));s->free_entries=70;s->used_entries=600;return ESP_OK;}
static inline esp_err_t nvs_open(const char*ns,int mode,nvs_handle_t*h){assert(!strcmp(ns,"pota_account"));if(!mode&&!legacy_refresh[0])return ESP_ERR_NOT_FOUND;*h=1;return ESP_OK;}
static inline esp_err_t nvs_get_str(nvs_handle_t h,const char*k,char*out,size_t*n){if(h!=1)return ESP_ERR_NOT_FOUND;const char*s=!strcmp(k,"refresh")?legacy_refresh:stored_username;if(!s[0])return ESP_ERR_NOT_FOUND;if(strlen(s)+1>*n)return ESP_FAIL;strcpy(out,s);*n=strlen(s)+1;return ESP_OK;}
static inline esp_err_t nvs_get_blob(nvs_handle_t h,const char*k,void*out,size_t*n){(void)h;assert(!strcmp(k,"session_v1"));if(h!=2||!saved_size)return ESP_ERR_NVS_NOT_FOUND;if(saved_size>*n)return ESP_FAIL;memcpy(out,saved_blob,saved_size);*n=saved_size;return ESP_OK;}
static inline esp_err_t nvs_set_blob(nvs_handle_t h,const char*k,const void*in,size_t n){(void)h;assert(h==2&&!strcmp(k,"session_v1")&&n<=sizeof(saved_blob)&&n>157);if(mock_nvs_full)return ESP_FAIL;writes++;memcpy(saved_blob,in,n);saved_size=n;memcpy(stored_username,saved_blob+4,96);memcpy(stored_refresh,saved_blob+156,n-156);return ESP_OK;}
static inline esp_err_t nvs_commit(nvs_handle_t h){(void)h;return ESP_OK;}
static inline void nvs_close(nvs_handle_t h){(void)h;}
static inline esp_err_t nvs_flash_init_partition(const char*p){assert(!strcmp(p,"pota_auth"));return ESP_OK;}
static inline esp_err_t nvs_open_from_partition(const char*p,const char*ns,int mode,nvs_handle_t*h){assert(!strcmp(p,"pota_auth")&&!strcmp(ns,"pota_account"));if(!mode&&!saved_size)return ESP_ERR_NOT_FOUND;*h=2;return ESP_OK;}
static inline esp_err_t nvs_erase_all(nvs_handle_t h){if(h==2){memset(stored_refresh,0,sizeof(stored_refresh));memset(saved_blob,0,sizeof(saved_blob));saved_size=0;}else{assert(h==1);memset(legacy_refresh,0,sizeof(legacy_refresh));memset(stored_username,0,sizeof(stored_username));}return ESP_OK;}

static int gate,mock_queue_fail;static unsigned gate_wait;
bool network_gate_acquire_named(const char*name,TickType_t wait){(void)name;gate_wait=wait;assert(!gate);if(mock_queue_fail)return false;gate=1;return true;}
void network_gate_release(void){assert(gate);gate=0;}
const char*network_gate_owner(void){return "MOCK PROVIDER";}
esp_err_t sd_storage_read_blob(const char*n,void*out,size_t size){(void)n;if(!cached_dx[0])return ESP_ERR_NOT_FOUND;assert(size==512);memcpy(out,cached_dx,512);return ESP_OK;}
esp_err_t sd_storage_write_blob(const char*n,const void*in,size_t size){(void)n;assert(size==512);memcpy(cached_dx,in,512);return ESP_OK;}
#define HTTP_EVENT_ON_DATA 1
#define HTTP_METHOD_POST 1
#define HTTP_METHOD_GET 0
typedef struct {int event_id,data_len;void*data,*user_data;} esp_http_client_event_t;
typedef struct {const char*url;esp_err_t(*event_handler)(esp_http_client_event_t*);void*user_data;unsigned timeout_ms;void*crt_bundle_attach;int method;int buffer_size_tx;const char*user_agent;} esp_http_client_config_t;
typedef struct {esp_http_client_config_t c;const char*target,*payload;int status;} client_t;
typedef client_t*esp_http_client_handle_t;
#define esp_crt_bundle_attach NULL
static inline client_t*esp_http_client_init(const esp_http_client_config_t*c){client_t*h=calloc(1,sizeof(*h));h->c=*c;h->status=200;return h;}
static inline int esp_http_client_set_header(client_t*h,const char*k,const char*v){if(!strcmp(k,"X-Amz-Target"))h->target=v;if(!strcmp(k,"Authorization")){assert(v[0]);assert(h->c.buffer_size_tx>=(int)strlen(v)+1024&&h->c.buffer_size_tx<=8192+1024);}return 0;}
static inline int esp_http_client_set_post_field(client_t*h,const char*v,int n){(void)n;h->payload=v;return 0;}
static inline int esp_http_client_get_status_code(client_t*h){return h->status;}
static int mock_socket_error,mock_tls_error,mock_tls_flags;
static inline int esp_http_client_get_errno(client_t*h){(void)h;return mock_socket_error;}
static inline int esp_http_client_get_and_clear_last_tls_error(client_t*h,int*error,int*flags){(void)h;*error=mock_tls_error;*flags=mock_tls_flags;return ESP_OK;}
static inline void esp_http_client_cleanup(client_t*h){free(h);}
static esp_err_t esp_http_client_perform(client_t*h);
'''
runner=r'''
#include "mock_sdk.h"
#include <ctype.h>
static time_t now=FAKE_TIME;
static time_t fake_time(time_t*p){if(p)*p=now;return now;}
#define time fake_time
#include "POTA_ACCOUNT_SOURCE"
#undef time
static unsigned scenario,requests,proofs;
bool ph_station(const char*s,char out[20]){size_t n=strlen(s);if(n<3||n>19)return false;for(size_t i=0;i<n;i++){if(!isalnum((unsigned char)s[i])&&s[i]!='/')return false;out[i]=toupper((unsigned char)s[i]);}out[n]=0;return true;}
static char*token(void){char raw[512],encoded[768];snprintf(raw,sizeof(raw),"{\"iss\":\"" ISSUER "\",\"aud\":\"" CLIENT "\",\"token_use\":\"id\",\"pota:callsign\":\"%s\",\"exp\":%lld}",scenario==5?"OTHER":"KF8EFV",(long long)now+3600);int n=EVP_EncodeBlock((unsigned char*)encoded,(unsigned char*)raw,strlen(raw));while(n&&encoded[n-1]=='=')encoded[--n]=0;for(int i=0;i<n;i++){if(encoded[i]=='+')encoded[i]='-';if(encoded[i]=='/')encoded[i]='_';}char*out=calloc(n+32,1);sprintf(out,"header.%s.signature",encoded);return out;}
static esp_err_t esp_http_client_perform(client_t*h){
 assert(gate);requests++;char body[4096]={0};
 mock_socket_error=mock_tls_error=mock_tls_flags=0;
 if(scenario==10){mock_socket_error=113;return ESP_FAIL;}
 if(scenario==11){mock_tls_error=-0x3000;mock_tls_flags=8;return ESP_FAIL;}
 if(scenario==12){esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_DATA,.data_len=32768,.data="x",.user_data=h->c.user_data};h->c.event_handler(&e);return ESP_OK;}
 if(scenario==13){esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_DATA,.data_len=4,.data="nope",.user_data=h->c.user_data};h->c.event_handler(&e);return ESP_OK;}
 if(scenario==19){assert(h->c.buffer_size_tx>1024);char*large=malloc(40001);memset(large,' ',40000);const char*json="{\"columns\":[],\"locations\":[]}";memcpy(large+40000-strlen(json),json,strlen(json));large[40000]=0;esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_DATA,.data_len=40000,.data=large,.user_data=h->c.user_data};h->c.event_handler(&e);free(large);return ESP_OK;}
 if(scenario==20){esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_DATA,.data_len=512*1024,.data="x",.user_data=h->c.user_data};h->c.event_handler(&e);return ESP_OK;}
 if(h->target){cJSON*j=cJSON_Parse(h->payload);assert(j);
  if(strstr(h->target,"GetTokensFromRefreshToken")){
    assert(!strcmp(str(j,"ClientId"),CLIENT)&&str(j,"RefreshToken")[0]);
    if(credentials->device[0])assert(!strcmp(str(j,"DeviceKey"),credentials->device));
    if(scenario==4){h->status=400;strcpy(body,"{\"__type\":\"NotAuthorizedException\"}");}
    else{char*t=token();snprintf(body,sizeof(body),"{\"AuthenticationResult\":{\"IdToken\":\"%s\"%s}}",t,scenario==15?",\"RefreshToken\":\"test-only-rotated-session\"":"");free(t);}
  }else if(strstr(h->target,"ConfirmDevice")){
    assert(!strcmp(str(j,"DeviceKey"),"us-east-2_00000000-0000-0000-0000-000000000000"));assert(!strcmp(str(j,"AccessToken"),"test-access-token"));cJSON*d=cJSON_GetObjectItem(j,"DeviceSecretVerifierConfig");assert(str(d,"Salt")[0]&&str(d,"PasswordVerifier")[0]);strcpy(body,"{\"UserConfirmationNecessary\":true}");
  }else if(strstr(h->target,"UpdateDeviceStatus")){
    assert(!strcmp(str(j,"DeviceRememberedStatus"),"not_remembered"));strcpy(body,"{}");
  }else if(strstr(h->target,"InitiateAuth")){
    assert(!strcmp(str(j,"AuthFlow"),"USER_SRP_AUTH"));cJSON*p=cJSON_GetObjectItem(j,"AuthParameters");assert(!strcmp(str(p,"SRP_A"),"EXPECTED_A"));snprintf(body,sizeof(body),"{\"ChallengeName\":\"PASSWORD_VERIFIER\",\"ChallengeParameters\":{\"USER_ID_FOR_SRP\":\"test-canonical-user\",\"SRP_B\":\"SERVER_B\",\"SALT\":\"f1a23456789abcdef0011223344556677\",\"SECRET_BLOCK\":\"SECRET_BLOCK\"}}");
  }else{assert(strstr(h->target,"RespondToAuthChallenge"));cJSON*p=cJSON_GetObjectItem(j,"ChallengeResponses");
   if(!strcmp(str(j,"ChallengeName"),"PASSWORD_VERIFIER")){proofs++;assert(!strcmp(str(p,"PASSWORD_CLAIM_SIGNATURE"),"EXPECTED_PROOF"));assert(!strcmp(str(p,"TIMESTAMP"),"Tue Nov 24 09:08:07 UTC 2026"));}
   if(scenario==3){h->status=400;strcpy(body,"{\"__type\":\"NotAuthorizedException\"}");}
   else if(scenario==2&&!strcmp(str(j,"ChallengeName"),"PASSWORD_VERIFIER"))strcpy(body,"{\"ChallengeName\":\"SOFTWARE_TOKEN_MFA\",\"Session\":\"test-session\"}");
   else if(scenario==6)strcpy(body,"{\"ChallengeName\":\"NEW_PASSWORD_REQUIRED\"}");
   else{if(!strcmp(str(j,"ChallengeName"),"SOFTWARE_TOKEN_MFA")){assert(!strcmp(str(p,"SOFTWARE_TOKEN_MFA_CODE"),"123456"));assert(!strcmp(str(p,"USERNAME"),"test-canonical-user"));}char*t=token();snprintf(body,sizeof(body),"{\"AuthenticationResult\":{\"IdToken\":\"%s\",\"RefreshToken\":\"test-only-renewable-session\"}}",t);free(t);}
  }
  if(scenario==14&&strstr(h->target,"RespondToAuthChallenge")&&h->status==200){cJSON*r=cJSON_Parse(body);cJSON*a=cJSON_GetObjectItem(r,"AuthenticationResult");if(a){cJSON_AddStringToObject(a,"AccessToken","test-access-token");cJSON*d=cJSON_AddObjectToObject(a,"NewDeviceMetadata");cJSON_AddStringToObject(d,"DeviceKey","us-east-2_00000000-0000-0000-0000-000000000000");cJSON_AddStringToObject(d,"DeviceGroupKey","test-device-group");char*t=cJSON_PrintUnformatted(r);assert(strlen(t)<sizeof(body));strcpy(body,t);free(t);}cJSON_Delete(r);}
  cJSON_Delete(j);
 }else if(strstr(h->c.url,".well-known"))strcpy(body,"{\"issuer\":\"" ISSUER "\"}");
 else if(strstr(h->c.url,"/user/callsigns"))strcpy(body,"[{\"callsign\":\"OTHER\",\"valid\":true}]");
 else if(strstr(h->c.url,"/hunter/"))strcpy(body,scenario==7?"{\"numEntities\":\"bad\"}":"{\"numEntities\":8}");
 else if(strstr(h->c.url,"/activator/"))strcpy(body,"{\"numEntities\":1}");else assert(0);
 esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_DATA,.data_len=(int)strlen(body),.data=body,.user_data=h->c.user_data};h->c.event_handler(&e);return ESP_OK;
}
int main(void){
 pota_account_init();pota_account_state_t s;assert(pota_account_copy(&s)&&!s.configured&&!s.dx_known);
 assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_OK);assert(pota_account_copy(&s)&&s.connected&&s.configured&&s.dx_known&&s.hunter_dx==8&&s.activator_dx==1);assert(requests==4&&proofs==1&&writes==1);assert(!strstr(stored_refresh,"Passw0rd")&&!strstr(cached_dx,"Passw0rd"));
 memset(credentials->refresh,0,sizeof(credentials->refresh));state.username[0]=0;
 assert(restore_session(2)&&!strcmp(credentials->refresh,stored_refresh)&&!strcmp(state.username,"test@example.invalid"));
 unsigned char current_blob[4252];memcpy(current_blob,saved_blob,saved_size);size_t current_size=saved_size;
 memmove(saved_blob+100,saved_blob+156,saved_size-156);saved_size-=56;saved_blob[0]=1;assert(restore_session(2)&&!strcmp(credentials->refresh,stored_refresh));memcpy(saved_blob,current_blob,current_size);saved_size=current_size;
 saved_blob[0]=3;assert(!restore_session(2));saved_blob[0]=2;
 unsigned after=requests;assert(pota_account_sync("KF8EFV")==ESP_ERR_TIMEOUT&&requests==after);
 now+=3700;unsigned previous_writes=writes;assert(pota_account_sync("KF8EFV")==ESP_OK&&writes==previous_writes);assert(pota_account_copy(&s)&&s.updated_at==now);
 now+=61;scenario=7;assert(pota_account_sync("KF8EFV")==ESP_ERR_INVALID_RESPONSE);assert(pota_account_copy(&s)&&s.dx_known&&s.hunter_dx==8&&s.updated_at==now-61);
 now+=3700;scenario=4;assert(pota_account_sync("KF8EFV")==ESP_ERR_INVALID_STATE);assert(pota_account_copy(&s)&&s.next_sync==INT64_MAX&&!s.connected);
 assert(pota_account_disconnect()==ESP_OK);assert(pota_account_copy(&s)&&!s.configured&&!s.dx_known&&!stored_refresh[0]&&!strcmp(cached_dx,"{}"));
 strcpy(legacy_refresh,"legacy-test-refresh");strcpy(stored_username,"legacy@example.invalid");
 assert(restore_session(1)&&!strcmp(credentials->refresh,"legacy-test-refresh")&&!strcmp(state.username,"legacy@example.invalid"));
 assert(pota_account_disconnect()==ESP_OK);
 now=FAKE_TIME;scenario=0;last_login_attempt=0;mock_nvs_full=1;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_FAIL&&!session_saved);assert(pota_account_copy(&s)&&strstr(s.message,"session could not be saved"));
 mock_nvs_full=0;last_login_attempt=0;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_OK&&session_saved&&saved_size);assert(pota_account_disconnect()==ESP_OK);
 now=FAKE_TIME;last_login_attempt=0;scenario=2;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_OK);assert(pota_account_copy(&s)&&s.needs_code&&!s.connected);assert(pota_account_code("123456","KF8EFV")==ESP_OK);assert(pota_account_copy(&s)&&s.connected&&!s.needs_code&&s.dx_known);
 assert(pota_account_disconnect()==ESP_OK);scenario=5;last_login_attempt=0;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_ERR_INVALID_STATE);assert(pota_account_copy(&s)&&!s.configured&&!s.dx_known);
 scenario=6;last_login_attempt=0;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_ERR_NOT_SUPPORTED);
 scenario=3;last_login_attempt=0;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")!=ESP_OK);assert(pota_account_copy(&s)&&!s.configured&&!s.dx_known);
 scenario=14;now=FAKE_TIME;last_login_attempt=0;assert(pota_account_connect("test@example.invalid","Test-only-Passw0rd!","KF8EFV")==ESP_OK);assert(credentials->device[0]);memset(credentials->device,0,sizeof(credentials->device));assert(restore_session(2)&&credentials->device[0]);
 scenario=19;cJSON*park_stats=NULL;assert(pota_account_park_stats("KF8EFV",false,&park_stats)==ESP_OK&&cJSON_IsArray(cJSON_GetObjectItem(park_stats,"locations")));cJSON_Delete(park_stats);
 scenario=20;park_stats=NULL;assert(pota_account_park_stats("KF8EFV",true,&park_stats)==ESP_ERR_INVALID_SIZE&&!park_stats);
 unsigned blocked_requests=requests;assert(xSemaphoreTake(operation,0));assert(pota_account_park_stats("KF8EFV",false,&park_stats)==ESP_ERR_TIMEOUT&&requests==blocked_requests);xSemaphoreGive(operation);
 now+=3700;scenario=15;unsigned rotated_writes=writes;assert(pota_account_sync("KF8EFV")==ESP_OK&&writes==rotated_writes+1);assert(!strcmp(stored_refresh,"test-only-rotated-session"));assert(pota_account_disconnect()==ESP_OK);
 scenario=0;unsigned before=requests;mock_free=63*1024;assert(pota_account_network_check()==ESP_ERR_NO_MEM&&requests==before&&!gate);assert(pota_account_copy(&s)&&strstr(s.message,"memory"));mock_free=1024*1024;
 mock_largest=15*1024;assert(pota_account_network_check()==ESP_ERR_NO_MEM&&!gate);mock_largest=1024*1024;
 mock_queue_fail=1;assert(pota_account_network_check()==ESP_ERR_TIMEOUT&&gate_wait==30000&&!gate&&requests==before);assert(pota_account_copy(&s)&&strstr(s.message,"network access"));mock_queue_fail=0;
 scenario=10;assert(pota_account_network_check()!=ESP_OK);assert(pota_account_copy(&s)&&strstr(s.message,"socket 113"));
 scenario=11;assert(pota_account_network_check()!=ESP_OK);assert(pota_account_copy(&s)&&strstr(s.message,"certificate"));
 scenario=12;assert(pota_account_network_check()==ESP_ERR_INVALID_SIZE);assert(pota_account_copy(&s)&&strstr(s.message,"size limit"));
 scenario=13;assert(pota_account_network_check()==ESP_ERR_INVALID_RESPONSE);assert(pota_account_copy(&s)&&strstr(s.message,"unreadable"));
 scenario=0;assert(pota_account_network_check()==ESP_OK);assert(pota_account_copy(&s)&&!s.configured&&!s.connected&&!s.dx_known&&strstr(s.message,"no credentials"));
 assert(!gate);puts("PASS: actual account client SRP exchange, identity binding, DX publication, renewal, throttling, malformed data retains cache, MFA, unsupported challenge, bad login, disconnect; device confirmation/renewal/rotation, dedicated-partition blob persistence, legacy restore, failed-save retry; no password persisted; ASan/UBSan");
}
'''
runner=runner.replace('FAKE_TIME',str(calendar.timegm((2026,11,24,9,8,7)))).replace('POTA_ACCOUNT_SOURCE',str(root/'main/pota_account.c')).replace('EXPECTED_A',f"{v['A']:0768x}").replace('SERVER_B',f"{v['B']:x}").replace('SECRET_BLOCK',v['block']).replace('EXPECTED_PROOF',proof)
# Replacement must not rewrite the JSON field name SECRET_BLOCK.
runner=runner.replace('\\"'+v['block']+'\\":','\\"SECRET_BLOCK\\":')
with tempfile.TemporaryDirectory(prefix='pota-account-') as tmp:
 p=Path(tmp);(p/'mock_sdk.h').write_text(sdk);(p/'runner.c').write_text(runner)
 for name in ['esp_err.h','esp_crt_bundle.h','esp_heap_caps.h','esp_http_client.h','esp_random.h','esp_log.h','esp_timer.h','nvs.h','nvs_flash.h','freertos/FreeRTOS.h','freertos/semphr.h','freertos/task.h','mbedtls/base64.h']:
  f=p/name;f.parent.mkdir(parents=True,exist_ok=True);f.write_text('#include "mock_sdk.h"\n')
 subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-Wno-deprecated-declarations','-fsanitize=address,undefined','-g','-I'+str(p),'-I'+str(root/'main'),'-I'+str(root/'managed_components/espressif__cjson/cJSON'),'-I/opt/homebrew/opt/openssl@3/include',str(p/'runner.c'),str(root/'main/pota_srp.c'),str(root/'managed_components/espressif__cjson/cJSON/cJSON.c'),'-L/opt/homebrew/opt/openssl@3/lib','-lcrypto','-lm','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
