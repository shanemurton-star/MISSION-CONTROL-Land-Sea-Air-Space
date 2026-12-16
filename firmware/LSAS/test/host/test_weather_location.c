#include "weather_service.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <stdlib.h>
#include <time.h>
#include "cJSON.h"
#define ESP_ERR_INVALID_RESPONSE 0x108
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
#define ESP_ERR_TIMEOUT 0x107
#define portMAX_DELAY 0xffffffffU
#define pdTRUE 1
#define REFRESH_SECONDS 600
#define pdMS_TO_TICKS(n) (n)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
static int lock=1, weather_task_handle=1;
static weather_result_t latest;
static double request_latitude,request_longitude;
static uint32_t location_revision;
static unsigned notifications, gate_acquires, gate_releases, fetched, cached, discarded;
static bool gate_ok=true,gate_held,change_during_fetch,fail_fetch;
static weather_snapshot_t saved;
static jmp_buf stop;
#define CACHE_NAMESPACE "weather"
#define CACHE_KEY "snapshot_v1"
#define NVS_READONLY 0
static size_t disk_size;
static weather_snapshot_t disk_snapshot;
typedef int nvs_handle_t;
static int nvs_open(const char *space,int mode,nvs_handle_t *h){(void)space;(void)mode;*h=1;return ESP_OK;}
static int nvs_get_blob(int h,const char *key,void *out,size_t *n){(void)h;(void)key;if(*n<disk_size)return ESP_ERR_INVALID_ARG;memcpy(out,&disk_snapshot,disk_size);*n=disk_size;return ESP_OK;}
static void nvs_close(int h){(void)h;}

static void xSemaphoreTake(int l,unsigned wait){(void)l;(void)wait;}
static void xSemaphoreGive(int l){(void)l;}
static void xTaskNotifyGive(int h){(void)h;notifications++;}
static unsigned ulTaskNotifyTake(int clear,unsigned wait){assert(clear&&wait);longjmp(stop,1);}
static bool network_gate_acquire_named(const char *name,unsigned timeout){assert(name&&timeout&&!gate_held);gate_acquires++;gate_held=gate_ok;return gate_ok;}
static void network_gate_release(void){assert(gate_held);gate_held=false;gate_releases++;}
static void publish(weather_status_t status,int error,const weather_snapshot_t *s){latest.status=status;latest.last_error=error;if(s)latest.snapshot=*s;}
static void cache_save(const weather_snapshot_t *s){assert(s->latitude==request_latitude&&s->longitude==request_longitude);cached++;saved=*s;}
static const char *esp_err_to_name(int e){(void)e;return "test";}
static const char *zip_fixture;
static unsigned zip_http_calls;
static bool low_memory,fail_https,malformed;
static size_t heap_caps_get_free_size(int caps){(void)caps;return low_memory?100:100000;}
static size_t heap_caps_get_largest_free_block(int caps){(void)caps;return low_memory?100:60000;}
static esp_err_t get_json(const char *url,cJSON **out){
 assert(gate_held);zip_http_calls++;*out=NULL;
 if(fail_https&&!strncmp(url,"https:",6))return ESP_ERR_TIMEOUT;
 *out=cJSON_Parse(malformed?"{\"places\":[{\"place name\":\"Waterford\",\"state abbreviation\":\"MI\",\"latitude\":\"nan\",\"longitude\":\"-83.4\"}]}":zip_fixture);
 return *out?ESP_OK:ESP_ERR_INVALID_RESPONSE;
}

static esp_err_t fetch_weather(weather_snapshot_t *s,double lat,double lon){
 assert(gate_held);fetched++;
 if(change_during_fetch){change_during_fetch=false;assert(weather_service_set_location(40.75,-74)==ESP_OK);discarded++;}
 *s=(weather_snapshot_t){.schema_version=3,.latitude=lat,.longitude=lon,.fetched_at_utc=1800000000+fetched,.temperature_f=72};
 return fail_fetch?ESP_ERR_TIMEOUT:ESP_OK;
}
static time_t forecast_now;
static time_t forecast_time(time_t *p){if(p)*p=forecast_now;return forecast_now;}
#define time forecast_time
#include "weather_location.inc"
#undef time
static void reset(void){latest=(weather_result_t){0};request_latitude=42.79;request_longitude=-83.63;location_revision=1;notifications=gate_acquires=gate_releases=fetched=cached=discarded=0;gate_ok=true;gate_held=change_during_fetch=fail_fetch=false;}
int main(int argc,char **argv){
 assert(argc==2);FILE *fixture=fopen(argv[1],"rb");assert(fixture);static char data[4096];size_t bytes=fread(data,1,sizeof(data)-1,fixture);assert(bytes&&feof(fixture));fclose(fixture);data[bytes]=0;zip_fixture=data;

 weather_snapshot_t alert_state={0};
 const char *responses[]={"{}","{\"features\":null}","{\"features\":[]}","{\"features\":[{\"properties\":{\"event\":\"Flood warning\",\"severity\":\"Severe\"}}]}"};
 for(unsigned i=0;i<4;i++){cJSON *json=cJSON_Parse(responses[i]);assert(json);parse_alerts(json,&alert_state);assert(alert_state.alert_status_valid==(i>=2));assert(alert_state.alert_count==(i==3?1:0));cJSON_Delete(json);}
 assert(!strcmp(alert_state.alert,"Flood warning"));
 /* Real NWS period order: Today/Tonight versus Tonight/Tomorrow. */
 cJSON *forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"isDaytime\":true,\"temperature\":52,\"shortForecast\":\"Sunny\"},{\"isDaytime\":false,\"temperature\":41,\"shortForecast\":\"Rain\"},{\"isDaytime\":true,\"temperature\":56,\"shortForecast\":\"Snow\"}]}}");
 weather_snapshot_t daily={0};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);
 assert(!strcmp(daily.today_condition,"Sunny")&&daily.today_high_f==52&&daily.today_low_f==41&&!strcmp(daily.tomorrow_condition,"Snow"));
 forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"isDaytime\":false,\"temperature\":39,\"shortForecast\":\"Chance light rain\"},{\"isDaytime\":true,\"temperature\":48,\"shortForecast\":\"Cloudy\"},{\"isDaytime\":false,\"temperature\":30,\"shortForecast\":\"Clear\"}]}}");
 assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);
 assert(!strcmp(daily.today_condition,"Chance light rain")&&daily.today_low_f==39&&daily.today_high_f==52&&daily.tomorrow_high_f==48&&daily.tomorrow_low_f==30&&!strcmp(daily.tomorrow_condition,"Cloudy"));
 daily.today_condition[0]=0;forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"isDaytime\":false,\"temperature\":40,\"shortForecast\":\"Rain\"}]}}");
 assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);assert(!strcmp(daily.today_condition,"Rain"));
 /* At 01:30 EST, Overnight started yesterday: Today must use Sunday's
    daytime and Sunday night, not label Sunday as Tomorrow. */
 forecast_now=1796538600;
 forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"name\":\"Overnight\",\"startTime\":\"2026-12-05T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":25,\"temperatureUnit\":\"F\",\"shortForecast\":\"Cloudy\"},{\"name\":\"Today\",\"startTime\":\"2026-12-06T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":34,\"temperatureUnit\":\"F\",\"shortForecast\":\"Snow\"},{\"name\":\"Tonight\",\"startTime\":\"2026-12-06T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":{\"value\":-5,\"unitCode\":\"wmoUnit:degC\"},\"shortForecast\":\"Mostly clear\"},{\"name\":\"Monday\",\"startTime\":\"2026-12-07T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":29,\"shortForecast\":\"Sunny\"},{\"name\":\"Monday Night\",\"startTime\":\"2026-12-07T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":10,\"shortForecast\":\"Clear\"}]}}");daily=(weather_snapshot_t){0};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);
 assert(daily.has_today_high&&daily.today_high_f==34&&daily.has_today_low&&daily.today_low_f==23);
 assert(daily.has_tomorrow_high&&daily.tomorrow_high_f==29&&daily.has_tomorrow_low&&daily.tomorrow_low_f==10);
 assert(!strcmp(daily.today_condition,"Snow"));
 forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"name\":\"Overnight\",\"startTime\":\"2026-12-05T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":25,\"temperatureUnit\":\"F\",\"shortForecast\":\"Cloudy\"},{\"name\":\"Today\",\"startTime\":\"2026-12-06T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":34,\"temperatureUnit\":\"F\",\"shortForecast\":\"Snow\"},{\"name\":\"Tonight\",\"startTime\":\"2026-12-06T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":{\"value\":null,\"unitCode\":\"wmoUnit:degC\"},\"shortForecast\":\"Mostly clear\"},{\"name\":\"Monday\",\"startTime\":\"2026-12-07T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":29,\"shortForecast\":\"Sunny\"},{\"name\":\"Monday Night\",\"startTime\":\"2026-12-07T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":10,\"shortForecast\":\"Clear\"}]}}");daily=(weather_snapshot_t){0};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);
 assert(daily.has_today_high&&!daily.has_today_low&&daily.has_tomorrow_low&&daily.tomorrow_low_f==10); /* Never borrow the next night. */
 forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"name\":\"Overnight\",\"startTime\":\"2026-12-05T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":25,\"temperatureUnit\":\"F\",\"shortForecast\":\"Cloudy\"},{\"name\":\"Today\",\"startTime\":\"2026-12-06T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":34,\"temperatureUnit\":\"F\",\"shortForecast\":\"Snow\"},{\"name\":\"Tonight\",\"startTime\":\"2026-12-06T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":{\"value\":null,\"unitCode\":\"wmoUnit:degC\"},\"shortForecast\":\"Mostly clear\"},{\"name\":\"Monday\",\"startTime\":\"2026-12-07T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":29,\"shortForecast\":\"Sunny\"},{\"name\":\"Monday Night\",\"startTime\":\"2026-12-07T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":10,\"shortForecast\":\"Clear\"}]}}");daily=(weather_snapshot_t){.fetched_at_utc=forecast_now-86400,.has_today_low=true,.today_low_f=99,.has_today_high=true,.today_high_f=99};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);assert(!daily.has_today_low&&daily.today_high_f==34);
 forecast_now=1798777800;forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"name\":\"Tonight\",\"startTime\":\"2026-12-31T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":31,\"shortForecast\":\"Rain\"},{\"name\":\"New Year\",\"startTime\":\"2027-01-01T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":40,\"shortForecast\":\"Cloudy\"},{\"name\":\"Friday Night\",\"startTime\":\"2027-01-01T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":20,\"shortForecast\":\"Clear\"}]}}");daily=(weather_snapshot_t){0};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);assert(!daily.has_today_high&&daily.today_low_f==31&&daily.tomorrow_high_f==40&&daily.tomorrow_low_f==20);
 /* Multiple daytime periods do not consume another calendar day. */
 forecast_now=1796567400;forecast=cJSON_Parse("{\"properties\":{\"periods\":[{\"name\":\"This Morning\",\"startTime\":\"2026-12-06T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":37,\"shortForecast\":\"Sunny\"},{\"name\":\"This Afternoon\",\"startTime\":\"2026-12-06T12:00:00-05:00\",\"isDaytime\":true,\"temperature\":34,\"shortForecast\":\"Cloudy\"},{\"name\":\"Tonight\",\"startTime\":\"2026-12-06T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":22,\"shortForecast\":\"Clear\"},{\"name\":\"Monday\",\"startTime\":\"2026-12-07T06:00:00-05:00\",\"isDaytime\":true,\"temperature\":30,\"shortForecast\":\"Sunny\"},{\"name\":\"Monday Night\",\"startTime\":\"2026-12-07T18:00:00-05:00\",\"isDaytime\":false,\"temperature\":18,\"shortForecast\":\"Clear\"}]}}");daily=(weather_snapshot_t){0};assert(forecast);parse_forecast(forecast,&daily);cJSON_Delete(forecast);assert(daily.has_today_low&&daily.today_low_f==22&&daily.today_high_f==37&&daily.tomorrow_high_f==30&&daily.tomorrow_low_f==18);
 forecast_now=0;
 weather_snapshot_t candidate;
 disk_size=sizeof(candidate)-16;assert(!cache_load(&candidate));
 disk_size=sizeof(candidate);disk_snapshot.schema_version=1;assert(!cache_load(&candidate));
 disk_snapshot=(weather_snapshot_t){.schema_version=4,.latitude=42.79,.longitude=-83.63,.alert_status_valid=true};assert(cache_load(&candidate)&&candidate.latitude==42.79&&candidate.alert_status_valid);
 disk_size=offsetof(weather_snapshot_t,condition_icon);disk_snapshot.schema_version=3;assert(cache_load(&candidate)&&!candidate.condition_icon[0]&&candidate.alert_status_valid);
 disk_size=offsetof(weather_snapshot_t,alert_status_valid);disk_snapshot.schema_version=2;assert(cache_load(&candidate)&&!candidate.alert_status_valid);
 reset();latest=(weather_result_t){.status=WEATHER_CURRENT,.snapshot={.schema_version=2,.latitude=42.79,.longitude=-83.63,.temperature_f=68}};
 assert(weather_service_set_location(42.79,-83.63)==ESP_OK&&location_revision==1&&latest.snapshot.temperature_f==68);
 assert(weather_service_set_location(40.75,-74)==ESP_OK&&location_revision==2&&!latest.snapshot.schema_version&&latest.status==WEATHER_LOADING);
 assert(weather_service_set_location(NAN,0)==ESP_ERR_INVALID_ARG&&location_revision==2);
 char name[40];double lat,lon;
 assert(weather_service_lookup_zip("1234x",name,sizeof(name),&lat,&lon)==ESP_ERR_INVALID_ARG&&!gate_acquires);
 gate_ok=false;assert(weather_service_lookup_zip("48327",name,sizeof(name),&lat,&lon)==ESP_ERR_TIMEOUT&&!gate_releases);
 gate_ok=true;assert(weather_service_lookup_zip("48327",name,sizeof(name),&lat,&lon)==ESP_OK&&!strcmp(name,"Waterford, MI")&&fabs(lat-42.6438)<1e-6&&fabs(lon+83.4076)<1e-6&&gate_releases==1&&!gate_held);
 fail_https=true;zip_http_calls=0;assert(weather_service_lookup_zip("48327",name,sizeof(name),&lat,&lon)==ESP_OK&&zip_http_calls==2&&!gate_held);fail_https=false;
 malformed=true;assert(weather_service_lookup_zip("48327",name,sizeof(name),&lat,&lon)==ESP_ERR_INVALID_RESPONSE&&!gate_held);malformed=false;
 low_memory=true;zip_http_calls=0;assert(weather_service_lookup_zip("48327",name,sizeof(name),&lat,&lon)==ESP_ERR_NO_MEM&&!zip_http_calls&&!gate_held);low_memory=false;
 reset();change_during_fetch=true;if(!setjmp(stop))weather_task(NULL);
 assert(fetched==2&&discarded==1&&cached==1&&saved.latitude==40.75&&saved.longitude==-74&&latest.status==WEATHER_CURRENT);
 assert(gate_acquires==2&&gate_releases==2&&!gate_held);
 reset();fail_fetch=true;if(!setjmp(stop))weather_task(NULL);assert(!cached&&latest.status==WEATHER_ERROR);
 reset();fail_fetch=true;latest.snapshot=(weather_snapshot_t){.schema_version=2,.latitude=42.79,.longitude=-83.63};if(!setjmp(stop))weather_task(NULL);assert(!cached&&latest.status==WEATHER_CACHED);
 weather_snapshot_t observation={0};strcpy(observation.condition,"Sunny");strcpy(observation.condition_icon,"https://api.weather.gov/icons/land/day/skc");
 cJSON *obs=cJSON_Parse("{\"properties\":{\"textDescription\":\"\",\"icon\":null,\"temperature\":{\"value\":4}}}");assert(obs);parse_observation(obs,&observation);cJSON_Delete(obs);
 assert(!observation.condition[0]&&!observation.condition_icon[0]&&observation.temperature_f>39);
 obs=cJSON_Parse("{\"properties\":{\"textDescription\":\"Fair\",\"icon\":\"https://api.weather.gov/icons/land/night/skc?size=medium\"}}");assert(obs);parse_observation(obs,&observation);cJSON_Delete(obs);
 assert(!strcmp(observation.condition,"Fair")&&strstr(observation.condition_icon,"/night/skc"));
 puts("Weather location PASS: actual setter invalidates wrong-location data, same-location retains it, ZIP requests own/release shared gate, stale in-flight success discarded, only current-location snapshot committed, failures retain only eligible cached data; NWS day/night, midnight rollover, quantity/Celsius and missing-low cases passed.");
}
