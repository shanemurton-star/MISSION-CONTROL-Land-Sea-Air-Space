#include "reach_summary.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#define portMAX_DELAY 1000
#define pdTRUE 1
#define NVS_READWRITE 1
static int lock=1;static bool unlocked=true;static char station_callsign[20]="K1ABC";static reach_summary_t reach_summary;
static signal_reach_result_t latest_storage,*latest_reach=&latest_storage;
static int64_t reach_next_fetch_us=7000000;
static int64_t esp_timer_get_time(void){return 2000000;}
static int xSemaphoreTake(int l,int wait){(void)l;(void)wait;return unlocked;}
static void xSemaphoreGive(int l){(void)l;}
typedef int nvs_handle_t;
static esp_err_t nvs_open(const char *s,int m,nvs_handle_t *h){(void)s;(void)m;*h=1;return ESP_OK;}
static esp_err_t nvs_set_str(int h,const char *k,const char *v){(void)h;(void)k;(void)v;return ESP_OK;}
static esp_err_t nvs_commit(int h){(void)h;return ESP_OK;}
static void nvs_close(int h){(void)h;}
#include "reach-publication.inc"
int main(void){
 static signal_reach_snapshot_t s={.schema_version=1,.fetched_at_utc=200,.receiver_count=2,.total_reports=3,.callsign="K1ABC"};s.spots[0].distance_miles=100;s.spots[1].distance_miles=200;s.spots[0].band_index=5;
 publish_reach(RADIO_SPOTS_CURRENT,ESP_OK,&s);reach_summary_t summary;assert(sizeof(summary)<=128&&radio_spots_service_copy_reach_summary(&summary));assert(summary.has_snapshot&&summary.fetched_at_utc==200&&summary.reports==3&&summary.farthest_miles==200&&summary.status==RADIO_SPOTS_CURRENT&&summary.next_refresh_utc>=time(NULL));
 s.fetched_at_utc=100;s.spots[1].distance_miles=900;publish_reach(RADIO_SPOTS_CACHED,ESP_OK,&s);assert(radio_spots_service_copy_reach_summary(&summary)&&summary.fetched_at_utc==200&&summary.farthest_miles==200&&summary.status==RADIO_SPOTS_CACHED);
 publish_reach(RADIO_SPOTS_ERROR,1,NULL);assert(radio_spots_service_copy_reach_summary(&summary)&&summary.has_snapshot&&summary.status==RADIO_SPOTS_ERROR&&summary.farthest_miles==200);
 assert(radio_spots_service_set_station_callsign("k2abc")==ESP_OK);assert(radio_spots_service_copy_reach_summary(&summary)&&!summary.has_snapshot&&!latest_reach->snapshot.schema_version);
 publish_reach(RADIO_SPOTS_CURRENT,ESP_OK,&s);assert(radio_spots_service_copy_reach_summary(&summary)&&!summary.has_snapshot);
 strcpy(s.callsign,"K2ABC");s.fetched_at_utc=1;s.receiver_count=0;publish_reach(RADIO_SPOTS_CURRENT,ESP_OK,&s);assert(radio_spots_service_copy_reach_summary(&summary)&&summary.has_snapshot&&!summary.distance_valid&&!strcmp(summary.callsign,"K2ABC"));
 unlocked=false;summary.reports=999;assert(!radio_spots_service_copy_reach_summary(&summary)&&summary.reports==999);puts("Reach publication PASS: actual service functions, status/cache preservation, older-cache rejection, foreign-result rejection, settings identity reset, empty snapshot and mutex miss.");
}
