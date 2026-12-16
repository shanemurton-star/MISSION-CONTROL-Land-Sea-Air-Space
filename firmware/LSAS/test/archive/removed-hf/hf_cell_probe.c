#include "hf_cell_probe.h"
#include "hf_request_bridge.h"
#include "hf_coeff_snapshot.h"
#include "hf_directional_snapshot.h"
#include "hf_directional_query.h"
#include "hf_pilot_check.h"
#include "hf_asset_service.h"
#include "sd_storage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <math.h>
#include <inttypes.h>

static const char *TAG="hf_cell_probe";
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static hf_probe_result_t latest;
static uint64_t generation;
static bool busy,cancelled;
enum { STACK_BYTES=48*1024 };
typedef struct {
    struct PathData path;struct hf_port_workspace workspace;hf_port_noise_view_t noise_view;
    hf_coeff_snapshot_t coefficients;hf_directional_snapshot_t antennas[2];hf_directional_pair_t pair;
    void *buffers[5];size_t sizes[3];
    uint64_t generation;int64_t began,budget,batch_began;unsigned checkpoints;bool interrupted;
} probe_job_t;
static probe_job_t *cached_job;
static hf_request_t cached_inputs;
static int64_t cache_expires;
static bool reaper_running;
static void clear_predictions(hf_probe_result_t *r)
{
    r->sample_count=0;memset(r->samples,0,sizeof(r->samples));
    r->distance_km=r->bmuf_mhz=r->snr_db=r->power_dbw=r->bcr_percent=0;
}
static void destroy_job(probe_job_t *job)
{
    if(!job) return;
    hf_coeff_snapshot_close(&job->coefficients);
    for(unsigned i=0;i<2;i++) hf_directional_snapshot_close(&job->antennas[i]);
    for(unsigned i=0;i<5;i++) heap_caps_free(job->buffers[i]);
    heap_caps_free(job);
}
static bool assets_match(const hf_request_t *a,const hf_request_t *b)
{
    return a->month==b->month && hf_pilot_descriptor(a,false)==hf_pilot_descriptor(b,false) &&
        hf_pilot_descriptor(a,true)==hf_pilot_descriptor(b,true) &&
        a->antenna_inputs.tx_broadside==b->antenna_inputs.tx_broadside &&
        a->antenna_inputs.rx_broadside==b->antenna_inputs.rx_broadside;
}
static void cache_reaper(void *unused)
{
    (void)unused;
    for(;;) {
        bool low=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<32*1024 ||
            heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<2*1024*1024;
        int64_t now=esp_timer_get_time();probe_job_t *discard=NULL;bool done=false;
        taskENTER_CRITICAL(&guard);
        if(!busy && cached_job && (low || cancelled || generation!=cached_job->generation || now>=cache_expires)) {
            discard=cached_job;cached_job=NULL;latest.cache_retained=false;
        }
        if(!busy && !cached_job) { reaper_running=false;done=true; }
        taskEXIT_CRITICAL(&guard);
        if(discard) { destroy_job(discard);ESP_LOGI(TAG,"CACHE released / expiry, invalidation or memory pressure"); }
        if(done) break;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    vTaskDeleteWithCaps(NULL);
}
static bool ensure_reaper(void)
{
    taskENTER_CRITICAL(&guard);bool existing=reaper_running;reaper_running=true;taskEXIT_CRITICAL(&guard);
    if(existing) return true;
    if(xTaskCreateWithCaps(cache_reaper,"hf_cache_reaper",4096,NULL,1,NULL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS) return true;
    taskENTER_CRITICAL(&guard);reaper_running=false;taskEXIT_CRITICAL(&guard);return false;
}
void hf_cell_probe_copy(hf_probe_result_t *out)
{
    if(!out) return;
    taskENTER_CRITICAL(&guard);*out=latest;out->busy=busy;taskEXIT_CRITICAL(&guard);
}
void hf_cell_probe_cancel(void)
{ taskENTER_CRITICAL(&guard);cancelled=true;cache_expires=0;taskEXIT_CRITICAL(&guard); }
void hf_cell_probe_invalidate(void)
{
    taskENTER_CRITICAL(&guard);
    if(generation!=UINT64_MAX) ++generation;
    cancelled=true;cache_expires=0;latest.phase=HF_PROBE_STALE;clear_predictions(&latest);
    taskEXIT_CRITICAL(&guard);
}
static void publish(const hf_probe_result_t *result)
{
    hf_probe_result_t snapshot=*result;
    if(snapshot.phase!=HF_PROBE_PASSED) clear_predictions(&snapshot);
    taskENTER_CRITICAL(&guard);
    if(result->generation==generation && !cancelled) latest=snapshot;
    taskEXIT_CRITICAL(&guard);
}
static bool checkpoint(void *context)
{
    probe_job_t *job=context;
    taskENTER_CRITICAL(&guard);
    bool stop=cancelled || job->generation!=generation;
    taskEXIT_CRITICAL(&guard);
    if(stop || esp_timer_get_time()-job->began>job->budget ||
       (job->batch_began && esp_timer_get_time()-job->batch_began>90000000LL) ||
       heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<24*1024) {
        job->interrupted=true;return false;
    }
    if(++job->checkpoints%4==0) vTaskDelay(pdMS_TO_TICKS(10));
    return true;
}
static void yield_calculation(void *context)
{ probe_job_t *job=context;if(!checkpoint(job)) longjmp(*job->path.hf_abort,1); }
static bool gain(void *context,bool rx,double frequency,double bearing,double elevation,double *out)
{
    probe_job_t *job=context;yield_calculation(job);
    return hf_directional_pair_gain(&job->pair,rx,frequency,bearing,elevation,out);
}
static bool copy_asset(probe_job_t *job,unsigned slot,const hf_asset_descriptor_t *asset,const char *folder)
{
    job->buffers[slot]=heap_caps_malloc(asset->bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job->buffers[slot]) return false;
    for(uint32_t offset=0;offset<asset->bytes;) {
        if(!checkpoint(job)) return false;
        const char *root=NULL;esp_err_t acquired=sd_storage_acquire(20,&root);
        if(acquired==ESP_ERR_TIMEOUT) { vTaskDelay(1);continue; }
        if(acquired!=ESP_OK) return false;
        char name[240];int n=snprintf(name,sizeof(name),"%s/hf/%s/%s",root,folder,asset->name);
        FILE *file=n>0 && n<(int)sizeof(name)?fopen(name,"rb"):NULL;
        size_t count=asset->bytes-offset;if(count>4096) count=4096;
        bool ok=file && !fseek(file,0,SEEK_END) && ftell(file)==asset->bytes &&
            !fseek(file,offset,SEEK_SET) && fread((char *)job->buffers[slot]+offset,1,count,file)==count && !ferror(file);
        if(file) fclose(file);
        sd_storage_release();
        if(!ok) return false;
        offset+=(uint32_t)count;vTaskDelay(1);
    }
    return true;
}
static void worker(void *unused)
{
    (void)unused;hf_probe_result_t result;hf_cell_probe_copy(&result);
    int64_t start=esp_timer_get_time();probe_job_t *job=NULL;
    const hf_request_t *r=&result.request;
    taskENTER_CRITICAL(&guard);
    job=cached_job;cached_job=NULL;
    bool reuse=job && job->generation+1==result.generation && start<cache_expires && assets_match(&cached_inputs,r);
    taskEXIT_CRITICAL(&guard);
    if(job && !reuse) { destroy_job(job);job=NULL; }
    const hf_asset_descriptor_t *assets[5]={hf_asset_descriptor((r->month-1)*2),
        hf_asset_descriptor((r->month-1)*2+1),hf_asset_descriptor(HF_ASSET_COUNT-1),
        hf_pilot_descriptor(r,false),hf_pilot_descriptor(r,true)};
    size_t required=sizeof(*job)+STACK_BYTES+1024*1024;
    for(unsigned i=0;i<5;i++) required+=assets[i]->bytes;
    result.phase=HF_PROBE_DEFERRED;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024 ||
       heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<(reuse?1024*1024:required) ||
       (!reuse && heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<assets[0]->bytes+1024*1024)) goto done;
    if(!job) job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job) goto done;
    job->generation=result.generation;job->began=start;job->budget=180000000LL;job->batch_began=0;job->interrupted=false;job->checkpoints=0;
    result.cache_hit=reuse;
    result.phase=HF_PROBE_LOADING;publish(&result);
    ESP_LOGI(TAG,"START generation=%" PRIu64 " month=%u band=%u hour=%u; immutable saved request, no chart publication",
        result.generation,r->month,r->band,r->hour);
    result.phase=HF_PROBE_FAILED;
    if(reuse) { ESP_LOGI(TAG,"CACHE HIT / same immutable monthly and antenna snapshots");goto calculate; }
    for(unsigned i=0;i<3;i++) {
        snprintf(result.stage,sizeof(result.stage),"Reading %s",assets[i]->name);
        result.phase=HF_PROBE_LOADING;publish(&result);result.phase=HF_PROBE_FAILED;
        job->sizes[i]=assets[i]->bytes;
        if(!copy_asset(job,i,assets[i],"coeff-v1")) goto done;
    }
    snprintf(result.stage,sizeof(result.stage),"Verifying monthly coefficients");
    result.phase=HF_PROBE_LOADING;publish(&result);result.phase=HF_PROBE_FAILED;
    if(hf_coeff_snapshot_open(&job->coefficients,r->month,job->buffers,job->sizes,checkpoint,job)!=HF_COEFF_OK) goto done;
    for(unsigned i=0;i<2;i++) {
        snprintf(result.stage,sizeof(result.stage),"Verifying %s antenna",i?"RX":"TX");
        result.phase=HF_PROBE_LOADING;publish(&result);result.phase=HF_PROBE_FAILED;
        job->began=esp_timer_get_time();job->budget=20000000LL;
        if(!copy_asset(job,i+3,assets[i+3],"antenna-pilot-v1") ||
           hf_directional_snapshot_open(&job->antennas[i],job->buffers[i+3],assets[i+3]->bytes,assets[i+3],
               i?r->antenna_inputs.rx_broadside:r->antenna_inputs.tx_broadside,checkpoint,job)!=HF_SNAPSHOT_OK) goto done;
    }
calculate:
    job->batch_began=result.batch?esp_timer_get_time():0;
    for(unsigned cell=0;cell<(result.batch?HF_PROBE_SAMPLES:1U);cell++) {
    hf_request_t cell_request=*r;
    if(result.batch) cell_request.hour=cell;
    memset(&job->path,0,sizeof(job->path));
    if(!hf_request_bind_path(&cell_request,&job->path) ||
       !hf_port_bind_noise(&job->path.noiseP,&job->coefficients.noise,&job->noise_view)) goto done;
    job->pair=(hf_directional_pair_t){&job->antennas[0].antenna,&job->antennas[1].antenna,
        job->antennas[0].stream,job->antennas[1].stream,r->antenna_inputs.tx_loss_tenths,r->antenna_inputs.rx_loss_tenths};
    job->path.hf_workspace=&job->workspace;job->path.hf_ionosphere=&job->coefficients.map;
    job->path.hf_variability=&job->coefficients.variation;
    job->path.hf_gain=gain;job->path.hf_gain_context=job;
    job->path.hf_yield=yield_calculation;job->path.hf_yield_context=job;
    snprintf(result.stage,sizeof(result.stage),"Calculating %u/%u / %02u:00 UTC",cell+1,result.batch?HF_PROBE_SAMPLES:1U,cell_request.hour);
    result.phase=HF_PROBE_RUNNING;publish(&result);
    job->began=esp_timer_get_time();job->budget=20000000LL;
    result.engine_status=hf_port_calculate(&job->path);
    result.calculation_ms+=(uint32_t)((esp_timer_get_time()-job->began)/1000);
    result.stack_unused=uxTaskGetStackHighWaterMark(NULL);
    result.phase=HF_PROBE_FAILED;
    if(result.engine_status!=RTN_P533OK || !checkpoint(job)) goto done;
    result.distance_km=job->path.distance;result.bmuf_mhz=job->path.BMUF;
    result.snr_db=job->path.SNR;result.power_dbw=job->path.Pr;result.bcr_percent=job->path.BCR;
    if(!isfinite(result.distance_km) || !isfinite(result.bmuf_mhz) || !isfinite(result.snr_db) ||
       !isfinite(result.power_dbw) || !isfinite(result.bcr_percent) || result.bcr_percent<0 || result.bcr_percent>100) goto done;
    result.samples[cell]=(hf_probe_sample_t){cell_request.hour,result.distance_km,result.bmuf_mhz,result.snr_db,result.power_dbw,result.bcr_percent};
    result.sample_count=cell+1;
    ESP_LOGI(TAG,"CELL generation=%" PRIu64 " sample=%u hour=%u engine=%d",result.generation,cell+1,cell_request.hour,result.engine_status);
    }
    result.phase=HF_PROBE_PASSED;
done:
    if(job && job->interrupted) result.phase=HF_PROBE_FAILED;
    hf_asset_service_release_diagnostic();
    /* Keep only successful, current, privately verified owners. The reaper
     * frees them off the UI thread after two idle minutes or invalidation. */
    if(job && result.phase==HF_PROBE_PASSED && ensure_reaper()) {
        taskENTER_CRITICAL(&guard);
        if(result.generation==generation && !cancelled) {
            cached_job=job;cached_inputs=*r;cache_expires=esp_timer_get_time()+120000000LL;
            job=NULL;result.cache_retained=true;
        }
        taskEXIT_CRITICAL(&guard);
    }
    destroy_job(job);
    result.elapsed_ms=(uint32_t)((esp_timer_get_time()-start)/1000);
    taskENTER_CRITICAL(&guard);
    if(result.generation==generation) {
        if(cancelled) result.phase=HF_PROBE_CANCELLED;
        if(result.phase!=HF_PROBE_PASSED) clear_predictions(&result);
        if(result.phase==HF_PROBE_PASSED) snprintf(result.stage,sizeof(result.stage),"Complete / %s",result.cache_retained?"Verified data retained for 2 minutes":"Storage released");
        latest=result;
    } else result.phase=HF_PROBE_STALE;
    busy=false;
    taskEXIT_CRITICAL(&guard);
    if(result.phase!=HF_PROBE_PASSED) clear_predictions(&result);
    ESP_LOGI(TAG,"STOP generation=%" PRIu64 " phase=%u engine=%d total_ms=%lu calc_ms=%lu stack_unused=%lu cache_hit=%u retained=%u samples=%u",
        result.generation,result.phase,result.engine_status,(unsigned long)result.elapsed_ms,
        (unsigned long)result.calculation_ms,(unsigned long)result.stack_unused,result.cache_hit,result.cache_retained,result.sample_count);
    vTaskDeleteWithCaps(NULL);
}
static esp_err_t start(const hf_request_t *request,bool batch)
{
    if(hf_cell_validate(request)!=HF_CELL_READY) return ESP_ERR_INVALID_ARG;
    taskENTER_CRITICAL(&guard);
    if(busy || generation==UINT64_MAX) { taskEXIT_CRITICAL(&guard);return ESP_ERR_INVALID_STATE; }
    busy=true;cancelled=false;
    latest=(hf_probe_result_t){.phase=HF_PROBE_QUEUED,.generation=++generation,.request=*request,.batch=batch};
    const uint64_t started_generation=generation;
    taskEXIT_CRITICAL(&guard);
    esp_err_t status=hf_asset_service_claim_diagnostic();
    if(status==ESP_OK && xTaskCreateWithCaps(worker,"hf_cell_probe",STACK_BYTES,NULL,1,NULL,
        MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {
        hf_asset_service_release_diagnostic();status=ESP_ERR_NO_MEM;
    }
    if(status!=ESP_OK) {
        taskENTER_CRITICAL(&guard);
        if(generation==started_generation) latest.phase=HF_PROBE_DEFERRED;
        busy=false;taskEXIT_CRITICAL(&guard);
    }
    return status;
}
esp_err_t hf_cell_probe_start(const hf_request_t *request) { return start(request,false); }
esp_err_t hf_cell_probe_start_batch(const hf_request_t *request) { return start(request,true); }
