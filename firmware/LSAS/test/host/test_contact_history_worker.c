/* Fault injection around the actual service worker, extracted from main source. */
#include "contact_history_index.h"
#include "logbook_storage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_INVALID_RESPONSE 0x108
#define ESP_ERR_TIMEOUT 0x107
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#define MALLOC_CAP_DMA 8
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffU
#define ESP_LOGI(tag,...) ((void)0)
static int lock=1;
static logbook_stats_t stats_store;
static logbook_stats_t *stats=&stats_store;
static bool contact_running;
typedef void *TaskHandle_t;
static TaskHandle_t contact_worker_handle;
static ham_contact_result_t contact_result;
static contact_history_index_t contact_index;
static contact_history_cache_t cache_store,*contact_cache=&cache_store;
static logbook_qso_t *records;
static unsigned record_count=8000,read_count,task_count;
static bool fail_lock,fail_read,fail_task,change_generation,low_memory;
static int64_t timer,read_delay;
static uint32_t cursor;
static pthread_mutex_t service_mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t notify_mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t notify_condition=PTHREAD_COND_INITIALIZER;
static pthread_t worker_thread;
static void (*worker_entry)(void *);
static unsigned notifications,worker_creations;
static bool idle,stop_worker,defer_worker,hold_worker;
static int xSemaphoreTake(int l,unsigned timeout)
{(void)l;return (timeout==0?pthread_mutex_trylock(&service_mutex):pthread_mutex_lock(&service_mutex))==0?pdTRUE:0;}
static void xSemaphoreGive(int l){(void)l;assert(!pthread_mutex_unlock(&service_mutex));}
static void *heap_caps_malloc(size_t n,unsigned caps){(void)caps;return malloc(n);}
static size_t heap_caps_get_free_size(unsigned caps){(void)caps;return low_memory?1:100000;}
static int64_t esp_timer_get_time(void){return timer;}
static void vTaskDelay(unsigned ticks){timer+=ticks*1000;}
static unsigned uxTaskGetStackHighWaterMark(void *t){(void)t;return 1000;}
static unsigned ulTaskNotifyTake(int clear,unsigned timeout)
{
    (void)clear;assert(timeout==portMAX_DELAY);pthread_mutex_lock(&notify_mutex);
    while(!notifications||hold_worker) {
        idle=true;pthread_cond_broadcast(&notify_condition);
        if(stop_worker){pthread_mutex_unlock(&notify_mutex);pthread_exit(NULL);}
        pthread_cond_wait(&notify_condition,&notify_mutex);
    }
    idle=false;unsigned n=notifications;notifications=0;pthread_mutex_unlock(&notify_mutex);return n;
}
static void *thread_main(void *argument){worker_entry(argument);return NULL;}
static int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,void *arg,int priority,void *handle,unsigned caps)
{
    (void)name;(void)priority;(void)caps;assert(stack>=6144&&handle&&arg==NULL);
    if(fail_task)return 0;task_count++;worker_creations++;worker_entry=fn;
    assert(!pthread_create(&worker_thread,NULL,thread_main,arg));*(TaskHandle_t *)handle=&worker_thread;return pdPASS;
}
static void wait_idle(void)
{
    if(!contact_worker_handle)return;pthread_mutex_lock(&notify_mutex);
    while(!idle||notifications)pthread_cond_wait(&notify_condition,&notify_mutex);
    pthread_mutex_unlock(&notify_mutex);
}
static void xTaskNotifyGive(TaskHandle_t handle)
{
    assert(handle==&worker_thread);pthread_mutex_lock(&notify_mutex);notifications++;idle=false;
    pthread_cond_broadcast(&notify_condition);
    if(!defer_worker)while(!idle||notifications)pthread_cond_wait(&notify_condition,&notify_mutex);
    pthread_mutex_unlock(&notify_mutex);
}
esp_err_t logbook_storage_begin_read_timed(logbook_iterator_t *i,uint32_t timeout)
{assert(timeout==250);memset(i,0,sizeof(*i));if(fail_lock)return ESP_ERR_TIMEOUT;i->active=true;i->record_count=i->remaining=record_count;cursor=0;return ESP_OK;}
bool logbook_storage_next(logbook_iterator_t *i,logbook_qso_t *q)
{if(fail_read){i->failed=true;return false;}if(!i->remaining)return false;assert(cursor<record_count);*q=records[cursor++];i->remaining--;read_count++;timer+=read_delay;return true;}
bool logbook_storage_read_record(logbook_iterator_t *i,uint32_t r,logbook_qso_t *q)
{assert(r<record_count);cursor=r;i->remaining=record_count-r;return logbook_storage_next(i,q);}
void logbook_storage_end_read(logbook_iterator_t *i){i->active=false;if(change_generation)stats->generation++;}
#include "contact_worker.inc"
static ham_contact_query_t query(const char *call)
{ham_contact_query_t q={0};snprintf(q.call,sizeof(q.call),"%s",call);return q;}
static void reset(void)
{wait_idle();free(contact_index.entries);memset(&contact_index,0,sizeof(contact_index));memset(&cache_store,0,sizeof(cache_store));memset(&contact_result,0,sizeof(contact_result));contact_running=false;fail_lock=fail_read=fail_task=change_generation=low_memory=false;timer=read_delay=0;read_count=task_count=0;}
int main(void)
{
    records=calloc(CONTACT_INDEX_MAX_RECORDS+1,sizeof(*records));assert(records);stats->generation=14;
    for(unsigned i=0;i<CONTACT_INDEX_MAX_RECORDS+1;i++) {
        snprintf(records[i].call,sizeof(records[i].call),"K%03uTEST",i%1000);strcpy(records[i].band,"20m");strcpy(records[i].mode,"FT8");records[i].qso_date=20261107;records[i].time_on=i;records[i].lotw_received=i%2?'N':'Y';
    }
    ham_contact_query_t a=query("K007TEST"),b=query("K008TEST"),missing=query("NOCONTACT");
    reset();fail_task=true;assert(logbook_service_request_contact(&a)==ESP_ERR_NO_MEM&&!contact_running&&!contact_worker_handle);
    fail_task=false;assert(ensure_contact_worker());wait_idle();assert(worker_creations==1);
    reset();assert(logbook_service_request_contact(&a)==ESP_OK);assert(contact_result.valid&&contact_result.qsos==8&&read_count==8000&&contact_index.ready);
    unsigned n=read_count;assert(logbook_service_request_contact(&b)==ESP_OK);assert(contact_result.valid&&contact_result.qsos==8&&read_count-n==8);
    n=read_count;unsigned tasks=task_count;low_memory=true;assert(logbook_service_request_contact(&a)==ESP_OK);assert(read_count==n&&task_count==tasks&&contact_result.valid);low_memory=false;
    assert(logbook_service_request_contact(&missing)==ESP_OK);assert(contact_result.valid&&!contact_result.qsos&&read_count==n);
    for(unsigned k=0;k<30;k++){char call[20];snprintf(call,sizeof(call),"K%03uTEST",k);ham_contact_query_t q=query(call);assert(logbook_service_request_contact(&q)==ESP_OK);assert(contact_result.qsos==8);}
    assert(contact_index.capacity==8000&&contact_index.count==8000);
    stats->generation++;n=read_count;assert(logbook_service_request_contact(&a)==ESP_OK);assert(read_count-n==8000&&contact_result.generation==15);
    ham_contact_query_t lower=query("k008test");n=read_count;
    assert(logbook_service_request_contact(&lower)==ESP_OK&&contact_result.valid&&contact_result.qsos==8&&read_count-n==8);
    assert(!strcmp(contact_result.query.call,"k008test")&&contact_result.recent_count==HAM_CONTACT_RECENT_MAX);
    reset();fail_lock=true;assert(logbook_service_request_contact(&a)==ESP_OK);assert(contact_result.failed&&!contact_result.valid);assert(contact_history_needs_request(&a,15,&a,15,&contact_result));fail_lock=false;
    assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid);assert(!contact_history_needs_request(&a,15,&a,15,&contact_result));
    reset();fail_read=true;assert(logbook_service_request_contact(&a)==ESP_OK);assert(!contact_result.valid&&!contact_index.ready);fail_read=false;assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid);
    reset();fail_task=true;low_memory=true;
    assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid&&!contact_running);
    assert(worker_creations==1); /* Existing worker requires no new task/TCB. */
    reset();change_generation=true;assert(logbook_service_request_contact(&a)==ESP_OK&&!contact_result.valid);assert(contact_result.failed);
    reset();read_delay=600000;assert(logbook_service_request_contact(&a)==ESP_OK&&!contact_result.valid&&!contact_index.ready);
    reset();record_count=CONTACT_INDEX_MAX_RECORDS+1;assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid&&!contact_index.ready);assert(read_count==record_count);
    reset();record_count=0;assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid&&contact_result.qsos==0);
    reset();record_count=8000;strcpy(a.country,"United States");assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.valid);n=read_count;strcpy(b.country,"Canada");assert(logbook_service_request_contact(&b)==ESP_OK&&read_count-n==8000);
    reset();record_count=8000;low_memory=true;
    for(unsigned k=0;k<200;k++) {
        char call[20];snprintf(call,sizeof(call),"K%03uTEST",k%1000);ham_contact_query_t q=query(call);
        assert(logbook_service_request_contact(&q)==ESP_OK&&contact_result.valid&&contact_result.qsos==8);
        assert(!contact_running&&worker_creations==1);
    }
    /* A pending lookup rejects another caller without spawning/overwriting. */
    reset();pthread_mutex_lock(&notify_mutex);hold_worker=true;defer_worker=true;pthread_mutex_unlock(&notify_mutex);
    assert(logbook_service_request_contact(&a)==ESP_OK&&contact_result.busy);
    assert(logbook_service_request_contact(&b)==ESP_ERR_INVALID_STATE&&contact_running);
    assert(ham_contact_query_equal(&contact_result.query,&a));
    pthread_mutex_lock(&notify_mutex);hold_worker=false;defer_worker=false;pthread_cond_broadcast(&notify_condition);pthread_mutex_unlock(&notify_mutex);
    wait_idle();assert(contact_result.valid&&contact_result.qsos==8);
    ham_contact_result_t pending={0};
    assert(strstr(contact_history_pending_message(&a,15,&pending,true,false),"memory"));
    pending.query=a;pending.busy=true;
    assert(!strcmp(contact_history_pending_message(&a,15,&pending,false,false),"Checking local history..."));
    assert(strstr(contact_history_pending_message(&b,15,&pending,false,false),"previous"));
    assert(strstr(contact_history_pending_message(&a,15,&pending,false,true),"delayed"));
    pending.busy=false;pending.valid=true;pending.generation=15;
    assert(contact_history_pending_message(&a,15,&pending,true,false)==NULL);
    assert(strstr(contact_history_pending_message(&a,16,&pending,false,false),"Retrying"));
    reset();free(records);
    pthread_mutex_lock(&notify_mutex);stop_worker=true;pthread_cond_broadcast(&notify_condition);pthread_mutex_unlock(&notify_mutex);
    pthread_join(worker_thread,NULL);
    puts("Contact history PASS: actual persistent pthread worker, one task across 200 uncached memory-pressure requests; cold/warm/cache paths; busy ownership; SD/read/time/generation/creation failure recovery; truthful pending states");
}
