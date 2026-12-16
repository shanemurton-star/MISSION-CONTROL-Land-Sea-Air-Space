#include "hf_asset_service.h"
#include "hf_asset_verifier.h"
#include "hf_antenna_selftest.h"
#include "hf_coeff_snapshot.h"
#include "sd_storage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <errno.h>
#include <string.h>

static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static hf_data_result_t latest;
static bool busy, cancel_requested;
static bool diagnostic_owned;
static uint32_t pilot_serial;
typedef struct { hf_asset_verifier_t verifier; hf_data_result_t result; } hf_check_job_t;

static void publish(const hf_data_result_t *result)
{ taskENTER_CRITICAL(&guard); latest=*result; taskEXIT_CRITICAL(&guard); }
void hf_asset_service_copy(hf_data_result_t *result)
{ if(!result) return; taskENTER_CRITICAL(&guard); *result=latest; taskEXIT_CRITICAL(&guard); }
void hf_asset_service_cancel(void)
{ taskENTER_CRITICAL(&guard); if(busy) cancel_requested=true; taskEXIT_CRITICAL(&guard); }
static bool cancelled(void)
{ taskENTER_CRITICAL(&guard); bool value=cancel_requested; taskEXIT_CRITICAL(&guard); return value; }
esp_err_t hf_asset_service_claim_diagnostic(void)
{
    taskENTER_CRITICAL(&guard);
    if(busy) { taskEXIT_CRITICAL(&guard);return ESP_ERR_INVALID_STATE; }
    busy=true;diagnostic_owned=true;taskEXIT_CRITICAL(&guard);return ESP_OK;
}
void hf_asset_service_release_diagnostic(void)
{
    taskENTER_CRITICAL(&guard);
    if(diagnostic_owned) { diagnostic_owned=false;busy=false; }
    taskEXIT_CRITICAL(&guard);
}

static void verify_worker(void *argument)
{
    hf_check_job_t *job=argument;
    unsigned assets[]={(job->result.month-1)*2,(job->result.month-1)*2+1,HF_ASSET_COUNT-1};
    uint32_t total=0, done=0;
    for(unsigned i=0;i<3;i++) total+=hf_asset_descriptor(assets[i])->bytes;
    int64_t deadline=esp_timer_get_time()+180000000LL;
    hf_asset_verifier_init(&job->verifier);
    for(unsigned i=0;i<3;i++) {
        const hf_asset_descriptor_t *asset=hf_asset_descriptor(assets[i]);
        snprintf(job->result.file,sizeof(job->result.file),"%s",asset->name);
        publish(&job->result);
        if(!hf_asset_verifier_begin(&job->verifier,assets[i])) {
            job->result.status=HF_DATA_WORKER_ERROR; goto finished;
        }
        while(job->verifier.status==HF_ASSET_READING) {
            if(cancelled()) { job->result.status=HF_DATA_CANCELLED; goto finished; }
            if(esp_timer_get_time()>deadline) { job->result.status=HF_DATA_TIMEOUT; goto finished; }
            if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24*1024) {
                job->result.status=HF_DATA_MEMORY_LOW; goto finished;
            }
            const char *root=NULL;
            esp_err_t acquired=sd_storage_acquire(20,&root);
            if(acquired==ESP_ERR_TIMEOUT) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
            if(acquired!=ESP_OK) { job->result.status=HF_DATA_STORAGE_ERROR; goto finished; }
            char path[240];
            int length=snprintf(path,sizeof(path),"%s/hf/coeff-v1/%s",root,asset->name);
            FILE *file=length>0 && (size_t)length<sizeof(path)?fopen(path,"rb"):NULL;
            int open_error=length>0 && (size_t)length<sizeof(path)?errno:EINVAL;
            bool opened=file!=NULL;
            hf_asset_verify_status_t status=file?hf_asset_verifier_step(&job->verifier,file):HF_ASSET_IO_ERROR;
            if(file) fclose(file);
            sd_storage_release();
            if(!opened || (status!=HF_ASSET_READING && status!=HF_ASSET_VERIFIED)) {
                job->result.status=!opened && open_error==ENOENT?HF_DATA_MISSING:
                    status==HF_ASSET_HASH_ERROR?HF_DATA_CORRUPT:
                    status==HF_ASSET_CRYPTO_ERROR?HF_DATA_WORKER_ERROR:HF_DATA_STORAGE_ERROR;
                goto finished;
            }
            job->result.percent=(unsigned)(((uint64_t)done+job->verifier.offset)*100/total);
            publish(&job->result);
            /* Every chunk releases storage and gives touch/network tasks time. */
            vTaskDelay(1);
        }
        done+=asset->bytes; job->result.files_verified=i+1;
    }
    job->result.status=HF_DATA_VERIFIED; job->result.percent=100;
finished:
    hf_asset_verifier_cancel(&job->verifier);
    publish(&job->result);
    heap_caps_free(job);
    taskENTER_CRITICAL(&guard); busy=false; taskEXIT_CRITICAL(&guard);
    vTaskDeleteWithCaps(NULL);
}

esp_err_t hf_asset_service_verify(unsigned month)
{
    if(month<1 || month>12) return ESP_ERR_INVALID_ARG;
    taskENTER_CRITICAL(&guard);
    if(busy) { taskEXIT_CRITICAL(&guard); return ESP_ERR_INVALID_STATE; }
    busy=true; cancel_requested=false;
    latest=(hf_data_result_t){.status=HF_DATA_CHECKING,.month=month};
    taskEXIT_CRITICAL(&guard);
    hf_check_job_t *job=NULL;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024) goto failed;
    job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job) goto failed;
    job->result=(hf_data_result_t){.status=HF_DATA_CHECKING,.month=month};
    if(xTaskCreateWithCaps(verify_worker,"hf_sd_check",12*1024,job,1,NULL,
                          MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS) return ESP_OK;
failed:
    heap_caps_free(job);
    taskENTER_CRITICAL(&guard); busy=false; latest.status=HF_DATA_WORKER_ERROR; taskEXIT_CRITICAL(&guard);
    return ESP_ERR_NO_MEM;
}

typedef struct {
    hf_data_result_t result;
    int64_t deadline;
    unsigned steps;
    char *buffer;
} antenna_test_job_t;
static bool antenna_checkpoint(void *context)
{
    antenna_test_job_t *job=context;
    if(cancelled()) { job->result.status=HF_DATA_CANCELLED; return false; }
    if(esp_timer_get_time()>job->deadline) { job->result.status=HF_DATA_TIMEOUT; return false; }
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24*1024) {
        job->result.status=HF_DATA_MEMORY_LOW; return false;
    }
    job->steps++;
    job->result.percent=job->steps*100/1512;
    if(job->steps%16==0) publish(&job->result);
    vTaskDelay(1); return true;
}
static void antenna_worker(void *argument)
{
    antenna_test_job_t *job=argument;
    int64_t started=esp_timer_get_time();
    job->deadline=started+60000000LL;
    unsigned compared=0;
    bool passed=hf_antenna_selftest(job->buffer,HF_ANTENNA_SELFTEST_BYTES,
        &compared,antenna_checkpoint,job);
    if(job->result.status==HF_DATA_ANTENNA_CHECKING)
        job->result.status=passed?HF_DATA_ANTENNA_PASSED:HF_DATA_ANTENNA_FAILED;
    job->result.files_verified=compared;
    if(passed) job->result.percent=100;
    printf("hf_antenna_check: synthetic_only=1 status=%u comparisons=%u elapsed_ms=%lld\n",
        (unsigned)job->result.status,compared,(long long)((esp_timer_get_time()-started)/1000));
    publish(&job->result);
    heap_caps_free(job->buffer); heap_caps_free(job);
    taskENTER_CRITICAL(&guard); busy=false; taskEXIT_CRITICAL(&guard);
    vTaskDeleteWithCaps(NULL);
}
esp_err_t hf_asset_service_test_antenna(void)
{
    taskENTER_CRITICAL(&guard);
    if(busy) { taskEXIT_CRITICAL(&guard); return ESP_ERR_INVALID_STATE; }
    busy=true; cancel_requested=false;
    latest=(hf_data_result_t){.status=HF_DATA_ANTENNA_CHECKING};
    taskEXIT_CRITICAL(&guard);
    antenna_test_job_t *job=NULL;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024) goto failed;
    job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job) goto failed;
    job->buffer=heap_caps_malloc(HF_ANTENNA_SELFTEST_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job->buffer) goto failed;
    job->result.status=HF_DATA_ANTENNA_CHECKING;
    if(xTaskCreateWithCaps(antenna_worker,"hf_ant_check",12*1024,job,1,NULL,
        MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS) return ESP_OK;
failed:
    if(job) heap_caps_free(job->buffer);
    heap_caps_free(job);
    taskENTER_CRITICAL(&guard); busy=false; latest.status=HF_DATA_WORKER_ERROR; taskEXIT_CRITICAL(&guard);
    return ESP_ERR_NO_MEM;
}

typedef struct {
    hf_data_result_t result;
    hf_pilot_workspace_t workspace;
    void *buffer;
    int64_t deadline;
    unsigned steps;
} pilot_job_t;
static bool pilot_checkpoint(void *context)
{
    pilot_job_t *job=context;
    if(cancelled()) { job->result.status=HF_DATA_CANCELLED;return false; }
    if(esp_timer_get_time()>job->deadline) { job->result.status=HF_DATA_TIMEOUT;return false; }
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24*1024) {
        job->result.status=HF_DATA_MEMORY_LOW;return false;
    }
    job->steps++;
    job->result.percent=job->steps*100/1200;
    if(job->result.percent>99) job->result.percent=99;
    if(job->steps%16==0) publish(&job->result);
    vTaskDelay(1);return true;
}
static bool pilot_snapshot(pilot_job_t *job,const hf_asset_descriptor_t *asset)
{
    for(uint32_t offset=0;offset<asset->bytes;) {
        if(!pilot_checkpoint(job)) return false;
        const char *root=NULL;esp_err_t acquired=sd_storage_acquire(20,&root);
        if(acquired==ESP_ERR_TIMEOUT) continue;
        if(acquired!=ESP_OK) { job->result.status=HF_DATA_STORAGE_ERROR;return false; }
        char path[240];int length=snprintf(path,sizeof(path),"%s/hf/antenna-pilot-v1/%s",root,asset->name);
        FILE *file=length>0 && (size_t)length<sizeof(path)?fopen(path,"rb"):NULL;
        int open_error=length>0 && (size_t)length<sizeof(path)?errno:EINVAL;
        size_t count=asset->bytes-offset;if(count>4096) count=4096;
        bool ok=file && !fseek(file,0,SEEK_END) && ftell(file)==(long)asset->bytes &&
            !fseek(file,offset,SEEK_SET) && fread((char *)job->buffer+offset,1,count,file)==count && !ferror(file);
        if(file) fclose(file);
        sd_storage_release();
        if(!ok) {
            job->result.status=!file && open_error==ENOENT?HF_DATA_MISSING:HF_DATA_STORAGE_ERROR;
            return false;
        }
        offset+=(uint32_t)count;
    }
    return true;
}
static void pilot_worker(void *argument)
{
    pilot_job_t *job=argument;job->deadline=esp_timer_get_time()+60000000LL;
    hf_pilot_samples_t samples[2];
    for(unsigned rx=0;rx<2;rx++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&job->result.pilot_request,rx!=0);
        if(!asset) { job->result.status=HF_DATA_PILOT_FAILED;goto finished; }
        snprintf(job->result.file,sizeof(job->result.file),"%s",asset->name);publish(&job->result);
        job->buffer=heap_caps_malloc(asset->bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!job->buffer) { job->result.status=HF_DATA_MEMORY_LOW;goto finished; }
        if(!pilot_snapshot(job,asset)) goto finished;
        hf_pilot_status_t status=hf_pilot_check(&job->workspace,job->buffer,asset->bytes,
            &job->result.pilot_request,rx!=0,&samples[rx],pilot_checkpoint,job);
        heap_caps_free(job->buffer);job->buffer=NULL;
        if(status!=HF_PILOT_PASSED) {
            if(job->result.status==HF_DATA_PILOT_CHECKING)
                job->result.status=status==HF_PILOT_CORRUPT?HF_DATA_CORRUPT:HF_DATA_PILOT_FAILED;
            goto finished;
        }
        job->result.files_verified=rx+1;
    }
    /* Publish samples together only after BOTH snapshot checks succeed. */
    job->result.pilot_tx=samples[0];job->result.pilot_rx=samples[1];
    job->result.status=HF_DATA_PILOT_PASSED;job->result.percent=100;
finished:
    job->result.elapsed_ms=(uint32_t)((esp_timer_get_time()-(job->deadline-60000000LL))/1000);
    job->result.completed_at=time(NULL);
    printf("hf_pilot_check: diagnostic_only=1 status=%u assets=%u elapsed_ms=%lld\n",
        (unsigned)job->result.status,job->result.files_verified,
        (long long)((esp_timer_get_time()-(job->deadline-60000000LL))/1000));
    heap_caps_free(job->buffer);publish(&job->result);heap_caps_free(job);
    taskENTER_CRITICAL(&guard);busy=false;taskEXIT_CRITICAL(&guard);
    vTaskDeleteWithCaps(NULL);
}
esp_err_t hf_asset_service_check_pilot(const hf_request_t *request)
{
    double tx,rx;
    if(!hf_pilot_descriptor(request,false) || !hf_pilot_descriptor(request,true) ||
       !hf_pilot_bearings(request,&tx,&rx)) return ESP_ERR_INVALID_ARG;
    taskENTER_CRITICAL(&guard);
    if(busy) { taskEXIT_CRITICAL(&guard);return ESP_ERR_INVALID_STATE; }
    busy=true;cancel_requested=false;
    uint32_t id=++pilot_serial;if(!id) id=++pilot_serial;
    latest=(hf_data_result_t){.status=HF_DATA_PILOT_CHECKING,.pilot_request=*request,.check_id=id};
    taskEXIT_CRITICAL(&guard);
    pilot_job_t *job=NULL;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024) goto failed;
    job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job) goto failed;
    job->result=(hf_data_result_t){.status=HF_DATA_PILOT_CHECKING,.pilot_request=*request,.check_id=id};
    if(xTaskCreateWithCaps(pilot_worker,"hf_pilot_check",12*1024,job,1,NULL,
        MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS) return ESP_OK;
failed:
    heap_caps_free(job);
    taskENTER_CRITICAL(&guard);busy=false;latest.status=HF_DATA_WORKER_ERROR;taskEXIT_CRITICAL(&guard);
    return ESP_ERR_NO_MEM;
}

typedef struct {
    hf_data_result_t result;
    hf_coeff_snapshot_t snapshot;
    void *buffers[3];size_t sizes[3];
    int64_t started,deadline;
    unsigned steps;
} coeff_job_t;
static bool coeff_checkpoint(void *context)
{
    coeff_job_t *job=context;
    if(cancelled()) { job->result.status=HF_DATA_CANCELLED;return false; }
    if(esp_timer_get_time()>job->deadline) { job->result.status=HF_DATA_TIMEOUT;return false; }
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24*1024) {
        job->result.status=HF_DATA_MEMORY_LOW;return false;
    }
    if(job->result.file[0]=='H') {
        unsigned ids[]={(job->result.month-1)*2,(job->result.month-1)*2+1,HF_ASSET_COUNT-1};
        uint32_t total=0,verified=0;
        for(unsigned i=0;i<3;i++) {
            total+=hf_asset_descriptor(ids[i])->bytes;
            if(i<job->snapshot.verified) verified+=hf_asset_descriptor(ids[i])->bytes;
        }
        if(job->snapshot.verified<3) verified+=job->snapshot.verifier.offset;
        job->result.percent=50+(unsigned)((uint64_t)verified*49/total);
    }
    if(++job->steps%4==0) { publish(&job->result);vTaskDelay(1); }
    return true;
}
static void coeff_worker(void *argument)
{
    coeff_job_t *job=argument;
    unsigned month=job->result.month;
    unsigned ids[]={(month-1)*2,(month-1)*2+1,HF_ASSET_COUNT-1};
    uint32_t total=0,copied=0;
    job->started=esp_timer_get_time();job->deadline=job->started+180000000LL;
    for(unsigned i=0;i<3;i++) total+=hf_asset_descriptor(ids[i])->bytes;
    for(unsigned i=0;i<3;i++) {
        const hf_asset_descriptor_t *asset=hf_asset_descriptor(ids[i]);
        snprintf(job->result.file,sizeof(job->result.file),"COPY / %s",asset->name);publish(&job->result);
        if(!coeff_checkpoint(job)) goto finished;
        job->sizes[i]=asset->bytes;
        job->buffers[i]=heap_caps_malloc(asset->bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!job->buffers[i]) { job->result.status=HF_DATA_MEMORY_LOW;goto finished; }
        for(uint32_t offset=0;offset<asset->bytes;) {
            if(!coeff_checkpoint(job)) goto finished;
            const char *root=NULL;esp_err_t acquired=sd_storage_acquire(20,&root);
            if(acquired==ESP_ERR_TIMEOUT) { vTaskDelay(1);continue; }
            if(acquired!=ESP_OK) { job->result.status=HF_DATA_STORAGE_ERROR;goto finished; }
            char path[240];int length=snprintf(path,sizeof(path),"%s/hf/coeff-v1/%s",root,asset->name);
            FILE *file=length>0 && length<(int)sizeof(path)?fopen(path,"rb"):NULL;
            bool opened=file!=NULL;
            int error=length>0 && length<(int)sizeof(path)?errno:EINVAL;
            size_t count=asset->bytes-offset;if(count>4096) count=4096;
            bool ok=file && !fseek(file,0,SEEK_END) && ftell(file)==asset->bytes &&
                !fseek(file,offset,SEEK_SET) && fread((char *)job->buffers[i]+offset,1,count,file)==count && !ferror(file);
            if(file) fclose(file);
            sd_storage_release();
            if(!ok) { job->result.status=!opened && error==ENOENT?HF_DATA_MISSING:HF_DATA_STORAGE_ERROR;goto finished; }
            offset+=(uint32_t)count;copied+=(uint32_t)count;
            job->result.percent=(unsigned)((uint64_t)copied*50/total);
            vTaskDelay(1); /* No SD lock held while yielding. */
        }
    }
    snprintf(job->result.file,sizeof(job->result.file),"HASH + PARSE PRIVATE DATA");publish(&job->result);
    hf_coeff_status_t status=hf_coeff_snapshot_open(&job->snapshot,month,job->buffers,
        job->sizes,coeff_checkpoint,job);
    if(status!=HF_COEFF_OK) {
        if(job->result.status==HF_DATA_SNAPSHOT_CHECKING)
            job->result.status=status==HF_COEFF_CORRUPT?HF_DATA_CORRUPT:HF_DATA_SNAPSHOT_FAILED;
        goto finished;
    }
    hf_ionosphere_parameters_t parameters;
    if(!coeff_checkpoint(job) || !hf_ionosphere_parameters(&job->snapshot.map,0,0,12,80,&parameters)) {
        if(job->result.status==HF_DATA_SNAPSHOT_CHECKING) job->result.status=HF_DATA_SNAPSHOT_FAILED;
        goto finished;
    }
    job->result.snapshot_fof2=parameters.fo_f2;job->result.snapshot_m3000=parameters.m3000_f2;
    job->result.files_verified=3;job->result.percent=100;job->result.status=HF_DATA_SNAPSHOT_PASSED;
finished:
    hf_coeff_snapshot_close(&job->snapshot);
    for(unsigned i=0;i<3;i++) heap_caps_free(job->buffers[i]);
    job->result.elapsed_ms=(uint32_t)((esp_timer_get_time()-job->started)/1000);
    job->result.completed_at=time(NULL);
    printf("hf_coeff_snapshot: diagnostic_only=1 status=%u month=%u files=%u elapsed_ms=%u all_owners_released=1\n",
        (unsigned)job->result.status,month,job->result.files_verified,(unsigned)job->result.elapsed_ms);
    publish(&job->result);heap_caps_free(job);
    taskENTER_CRITICAL(&guard);busy=false;taskEXIT_CRITICAL(&guard);
    vTaskDeleteWithCaps(NULL);
}
esp_err_t hf_asset_service_check_snapshot(unsigned month)
{
    if(month<1 || month>12) return ESP_ERR_INVALID_ARG;
    taskENTER_CRITICAL(&guard);
    if(busy) { taskEXIT_CRITICAL(&guard);return ESP_ERR_INVALID_STATE; }
    busy=true;cancel_requested=false;
    latest=(hf_data_result_t){.status=HF_DATA_SNAPSHOT_CHECKING,.month=month};
    taskEXIT_CRITICAL(&guard);
    coeff_job_t *job=NULL;
    size_t needed=sizeof(*job)+1024*1024;
    unsigned ids[]={(month-1)*2,(month-1)*2+1,HF_ASSET_COUNT-1};
    for(unsigned i=0;i<3;i++) needed+=hf_asset_descriptor(ids[i])->bytes;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024 ||
       heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<needed ||
       heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<hf_asset_descriptor(ids[0])->bytes+1024*1024) goto failed;
    job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!job) goto failed;
    job->result=(hf_data_result_t){.status=HF_DATA_SNAPSHOT_CHECKING,.month=month};
    if(xTaskCreateWithCaps(coeff_worker,"hf_coeff_owner",12*1024,job,1,NULL,
        MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS) return ESP_OK;
failed:
    heap_caps_free(job);taskENTER_CRITICAL(&guard);busy=false;latest.status=HF_DATA_MEMORY_LOW;taskEXIT_CRITICAL(&guard);
    return ESP_ERR_NO_MEM;
}
