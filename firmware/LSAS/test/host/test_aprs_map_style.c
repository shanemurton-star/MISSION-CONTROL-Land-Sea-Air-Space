#include "aprs_map_style.h"
#include "map_tile_owner.h"
#include "sd_storage.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
size_t test_internal_free=256U*1024U;
static pota_map_result_t raw;static pota_map_lease_t *raw_lease;
static void (*job)(void*);static unsigned jobs;static int64_t clock_us=1000000;
static uint8_t *cache;static size_t cache_size;static unsigned reads,writes;
SemaphoreHandle_t xSemaphoreCreateMutex(void){static int m;return &m;}
int xSemaphoreTake(SemaphoreHandle_t p,TickType_t t){(void)p;(void)t;return 1;}
void xSemaphoreGive(SemaphoreHandle_t p){(void)p;}
int xTaskCreate(void (*fn)(void*),const char *n,unsigned s,void *a,unsigned p,void *h){(void)n;(void)s;(void)a;(void)p;(void)h;assert(!job);job=fn;jobs++;return pdPASS;}
void vTaskDelay(unsigned n){clock_us+=n*1000;}
void vTaskDelete(void *p){(void)p;}
int64_t esp_timer_get_time(void){return clock_us;}
static void run(void){assert(job);void(*fn)(void*)=job;job=NULL;fn(NULL);}
bool pota_service_acquire_map(pota_map_result_t *out,pota_map_lease_t **p){*out=raw;*p=raw_lease;map_tile_owner_retain(*p);return true;}
void pota_service_release_map(pota_map_lease_t *p){map_tile_owner_release(p);}
esp_err_t sd_storage_read_blob(const char *name,void *p,size_t n){assert(strstr(name,"aprs_v4_"));reads++;if(!cache||n!=cache_size)return ESP_ERR_INVALID_ARG;memcpy(p,cache,n);return ESP_OK;}
esp_err_t sd_storage_write_blob(const char *name,const void *p,size_t n){assert(strstr(name,"aprs_v4_"));writes++;free(cache);cache=malloc(n);cache_size=n;memcpy(cache,p,n);return ESP_OK;}
esp_err_t sd_storage_read_blob_wait(const char*n,void*p,size_t s,uint32_t ms){assert(ms==20);return sd_storage_read_blob(n,p,s);}
esp_err_t sd_storage_write_blob_wait(const char*n,const void*p,size_t s,uint32_t ms){assert(ms==20);return sd_storage_write_blob(n,p,s);}
int main(int argc,char **argv){assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);uint8_t *png=malloc(n),*before=malloc(n);assert(fread(png,1,n,f)==n);fclose(f);memcpy(before,png,n);raw_lease=map_tile_owner_create();assert(map_tile_owner_adopt(raw_lease,0,png));raw=(pota_map_result_t){.generation=1,.ready=true,.zoom=6,.tile_count=1,.left_world_pixel=4000,.top_world_pixel=6000};raw.tiles[0]=(pota_map_tile_t){.data=png,.size=n};
 pota_map_result_t a,b;pota_map_lease_t *la,*lb;
 test_internal_free=20U*1024U;assert(!aprs_map_style_acquire(1,&a,&la)&&!job);char status[80];aprs_map_style_feedback(status,sizeof(status));assert(strstr(status,"MEMORY"));test_internal_free=32U*1024U;clock_us+=5000000;
 assert(!aprs_map_style_acquire(1,&a,&la)&&job);assert(!aprs_map_style_acquire(1,&a,&la)&&jobs==1);run();assert(aprs_map_style_acquire(1,&a,&la));assert(a.rgb565&&a.generation==1&&a.tiles[0].size==131072&&a.tiles[0].data!=png&&!memcmp(before,png,n));assert(writes==1);map_tile_owner_retain(la); /* trail lease */
 uint16_t pixel=((const uint16_t*)a.tiles[0].data)[100];raw.generation=2;raw.center_latitude=43;assert(!aprs_map_style_acquire(2,&b,&lb));assert(((const uint16_t*)a.tiles[0].data)[100]==pixel);run();assert(aprs_map_style_acquire(2,&b,&lb));assert(writes==1&&reads==2);assert(b.center_latitude==43&&b.generation==2);map_tile_owner_release(la);assert(((const uint16_t*)a.tiles[0].data)[100]==pixel);map_tile_owner_release(la);
 aprs_map_style_discard();assert(((const uint16_t*)b.tiles[0].data)[100]==pixel);map_tile_owner_release(lb);
 raw.generation=3;raw.tiles[0].size=12;assert(!aprs_map_style_acquire(3,&b,&lb));run();unsigned previous=jobs;assert(!aprs_map_style_acquire(3,&b,&lb)&&jobs==previous);clock_us+=31000000;assert(!aprs_map_style_acquire(3,&b,&lb)&&job);raw.tiles[0].size=n;aprs_map_style_discard();run();
 clock_us+=31000000;raw.generation=4;assert(!aprs_map_style_acquire(4,&b,&lb));aprs_map_style_discard();run(); /* closed page cancels without installing */
 assert(!aprs_map_style_acquire(4,&b,&lb)&&job);run();assert(aprs_map_style_acquire(4,&b,&lb));map_tile_owner_release(lb);aprs_map_style_discard();
 cache[cache_size-1]^=1;raw.generation=5;unsigned before_write=writes;assert(!aprs_map_style_acquire(5,&b,&lb));run();assert(aprs_map_style_acquire(5,&b,&lb)&&writes==before_write+1);map_tile_owner_release(lb);aprs_map_style_discard();
 raw.generation=6;assert(!aprs_map_style_acquire(6,&b,&lb));run();assert(aprs_map_style_acquire(6,&b,&lb));map_tile_owner_release(lb);aprs_map_style_pause();previous=jobs;assert(aprs_map_style_acquire(6,&b,&lb)&&jobs==previous);map_tile_owner_release(lb);aprs_map_style_pause();clock_us+=31000000;aprs_map_style_maintenance();assert(!aprs_map_style_acquire(6,&b,&lb)&&job);run();assert(aprs_map_style_acquire(6,&b,&lb));map_tile_owner_release(lb);aprs_map_style_discard();
 map_tile_owner_release(raw_lease);free(before);free(cache);
 puts("APRS worker/cache PASS: immutable input, cache reuse, generation handoff, retained trail, failed retry, cancellation and teardown");}
