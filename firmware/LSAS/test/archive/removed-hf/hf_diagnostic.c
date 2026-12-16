#include "hf_diagnostic.h"
#include "hf_fixture.h"
#include "hf_asset_service.h"
#include "hf_directional_snapshot.h"
#include "hf_directional_query.h"
#include "hf_coeff_snapshot.h"
#include "sd_storage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <inttypes.h>
#include <math.h>
#include <string.h>

static const char *TAG="hf_diagnostic";
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
extern const unsigned char fixture_start[] asm("_binary_hf_directional_october_bin_start");
extern const unsigned char fixture_end[] asm("_binary_hf_directional_october_bin_end");
#else
extern const unsigned char fixture_start[] asm("_binary_hf_october_bin_start");
extern const unsigned char fixture_end[] asm("_binary_hf_october_bin_end");
#endif
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static hf_engine_result_t latest;
static bool cancel_requested;
void hf_diagnostic_copy(hf_engine_result_t *result)
{ if(!result) return;taskENTER_CRITICAL(&guard);*result=latest;taskEXIT_CRITICAL(&guard); }
void hf_diagnostic_cancel(void)
{ taskENTER_CRITICAL(&guard);cancel_requested=true;taskEXIT_CRITICAL(&guard); }
static bool cancelled(void)
{ taskENTER_CRITICAL(&guard);bool value=cancel_requested;taskEXIT_CRITICAL(&guard);return value; }
static void publish(const hf_engine_result_t *result)
{ taskENTER_CRITICAL(&guard);latest=*result;taskEXIT_CRITICAL(&guard); }
enum { STACK_BYTES=48*1024, INTERNAL_RESERVE=24*1024 };
typedef struct {
    struct PathData path;
    struct hf_port_workspace workspace;
    hf_noise_data_t noise;
    hf_variability_t variation;
    hf_ionosphere_cache_t cache;
    hf_port_noise_view_t noise_view;
    hf_fixture_t fixture;
    int64_t case_start;
    int64_t budget_us;
    unsigned checkpoints;
    unsigned probe_stop;
    bool deadline;
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    hf_coeff_snapshot_t coefficients;
    void *coefficient_buffers[3];size_t coefficient_sizes[3];
#endif
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
    hf_directional_snapshot_t antennas[2];
    void *antenna_buffers[2];
    hf_directional_pair_t pair;
#endif
} diagnostic_t;

static bool checkpoint(void *context)
{
    diagnostic_t *job=context;
    if(cancelled()) return false;
    if(esp_timer_get_time()-job->case_start>(job->budget_us?job->budget_us:20*1000000LL) ||
       heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)<INTERNAL_RESERVE) {
        job->deadline=true;
        return false;
    }
    ++job->checkpoints;
    if(job->probe_stop && job->checkpoints==job->probe_stop) return false;
    if(job->checkpoints%4==0) vTaskDelay(pdMS_TO_TICKS(10));
    return true;
}
static void yield_calculation(void *context)
{
    diagnostic_t *job=context;
    if(!checkpoint(context)) longjmp(*job->path.hf_abort,1);
}
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
static bool diagnostic_gain(void *context,bool rx,double frequency,double bearing,double elevation,double *out)
{
    diagnostic_t *job=context;
    yield_calculation(job);
    return hf_directional_pair_gain(&job->pair,rx,frequency,bearing,elevation,out);
}
static bool load_snapshot(diagnostic_t *job,unsigned rx,const hf_asset_descriptor_t *asset)
{
    job->case_start=esp_timer_get_time();job->checkpoints=0;job->deadline=false;
    job->antenna_buffers[rx]=heap_caps_malloc(asset->bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job->antenna_buffers[rx]) return false;
    for(uint32_t offset=0;offset<asset->bytes;) {
        if(!checkpoint(job)) return false;
        const char *root=NULL;esp_err_t acquired=sd_storage_acquire(20,&root);
        if(acquired==ESP_ERR_TIMEOUT) { vTaskDelay(1);continue; }
        if(acquired!=ESP_OK) return false;
        char name[240];int length=snprintf(name,sizeof(name),"%s/hf/antenna-pilot-v1/%s",root,asset->name);
        FILE *file=length>0 && length<(int)sizeof(name)?fopen(name,"rb"):NULL;
        size_t count=asset->bytes-offset;if(count>4096) count=4096;
        bool ok=file && !fseek(file,0,SEEK_END) && ftell(file)==asset->bytes &&
            !fseek(file,offset,SEEK_SET) && fread((char *)job->antenna_buffers[rx]+offset,1,count,file)==count && !ferror(file);
        if(file) fclose(file);
        sd_storage_release();
        if(!ok) return false;
        offset+=(uint32_t)count;vTaskDelay(1);
    }
    return hf_directional_snapshot_open(&job->antennas[rx],job->antenna_buffers[rx],asset->bytes,
        asset,rx?HF_FIXTURE_RX_ROTATION:HF_FIXTURE_TX_ROTATION,checkpoint,job)==HF_SNAPSHOT_OK;
}
#endif
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
static bool load_coefficients(diagnostic_t *job)
{
    const unsigned ids[]={18,19,HF_ASSET_COUNT-1}; /* FIXED October reference profile */
    job->case_start=esp_timer_get_time();job->budget_us=180000000LL;
    for(unsigned i=0;i<3;i++) {
        const hf_asset_descriptor_t *asset=hf_asset_descriptor(ids[i]);
        job->coefficient_sizes[i]=asset->bytes;
        job->coefficient_buffers[i]=heap_caps_malloc(asset->bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!job->coefficient_buffers[i]) return false;
        for(uint32_t offset=0;offset<asset->bytes;) {
            if(!checkpoint(job)) return false;
            const char *root=NULL;esp_err_t acquired=sd_storage_acquire(20,&root);
            if(acquired==ESP_ERR_TIMEOUT) { vTaskDelay(1);continue; }
            if(acquired!=ESP_OK) return false;
            char name[240];int length=snprintf(name,sizeof(name),"%s/hf/coeff-v1/%s",root,asset->name);
            FILE *file=length>0 && length<(int)sizeof(name)?fopen(name,"rb"):NULL;
            size_t count=asset->bytes-offset;if(count>4096) count=4096;
            bool ok=file && !fseek(file,0,SEEK_END) && ftell(file)==asset->bytes &&
                !fseek(file,offset,SEEK_SET) && fread((char *)job->coefficient_buffers[i]+offset,1,count,file)==count && !ferror(file);
            if(file) fclose(file);
            sd_storage_release();
            if(!ok) return false;
            offset+=(uint32_t)count;vTaskDelay(1);
        }
    }
    bool ok=hf_coeff_snapshot_open(&job->coefficients,10,job->coefficient_buffers,
        job->coefficient_sizes,checkpoint,job)==HF_COEFF_OK;
    job->budget_us=20000000LL;return ok;
}
#endif
static void run_diagnostic(void *unused)
{
    (void)unused;
    ESP_LOGI(TAG,"Reference test queued: 90 s startup delay; no forecast publishing or SD/network writes");
    for(unsigned i=0;i<90 && !cancelled();i++) vTaskDelay(pdMS_TO_TICKS(1000));
    hf_engine_result_t result;hf_diagnostic_copy(&result);
    result.phase=HF_ENGINE_SKIPPED;
    bool claimed=false;
    diagnostic_t *job=NULL;
    FILE *file=NULL;
    if(cancelled()) { result.phase=HF_ENGINE_CANCELLED;goto done; }
    if(hf_asset_service_claim_diagnostic()!=ESP_OK) { ESP_LOGW(TAG,"Skipped: other HF job active");goto done; }
    claimed=true;
    size_t required=sizeof(*job)+STACK_BYTES+1024*1024,largest=sizeof(*job)+1024*1024;
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    const unsigned ids[]={18,19,HF_ASSET_COUNT-1};
    for(unsigned i=0;i<3;i++) required+=hf_asset_descriptor(ids[i])->bytes;
    required+=2*219058;largest=hf_asset_descriptor(18)->bytes+1024*1024;
#endif
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<48*1024 ||
       heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<required ||
       heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<largest) {
        ESP_LOGW(TAG,"Skipped: insufficient memory reserve"); goto done;
    }
    job=heap_caps_calloc(1,sizeof(*job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!job) { ESP_LOGW(TAG,"Skipped: PSRAM allocation failed"); goto done; }
    ESP_LOGI(TAG,"START fixed=%u stack=%u PSRAM bytes; internal free=%u",
             (unsigned)sizeof(*job),STACK_BYTES,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    file=hf_fixture_open(&job->fixture,fixture_start,fixture_end-fixture_start,&job->noise,&job->variation);
    result.phase=HF_ENGINE_FAILED;
    if(!file || !hf_ionosphere_cache_bind(&job->cache,file)) {
        ESP_LOGE(TAG,"FAIL: embedded fixture initialization"); goto done;
    }
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    result.phase=HF_ENGINE_LOADING;publish(&result);
    if(!load_coefficients(job)) { result.phase=HF_ENGINE_FAILED;ESP_LOGE(TAG,"FAIL: private October coefficients; no fixture fallback");goto done; }
    ESP_LOGI(TAG,"REAL_DATA October map/noise/variation privately verified; retained through all cases; no fixture model reads");
#endif
    job->path.hf_workspace=&job->workspace;
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    job->path.hf_variability=&job->coefficients.variation;job->path.hf_ionosphere=&job->coefficients.map;
#else
    job->path.hf_variability=&job->variation; job->path.hf_ionosphere=&job->cache;
#endif
    job->path.hf_yield=yield_calculation; job->path.hf_yield_context=job;
    if(!hf_port_bind_noise(&job->path.noiseP,
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
        &job->coefficients.noise,
#else
        &job->noise,
#endif
        &job->noise_view)) { result.phase=HF_ENGINE_FAILED;goto done; }
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
    if(!job->fixture.directional) { ESP_LOGE(TAG,"FAIL: wrong diagnostic fixture kind");goto done; }
    result.phase=HF_ENGINE_LOADING;publish(&result);
    hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    for(unsigned rx=0;rx<2;rx++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,rx!=0);
        if(!asset || !load_snapshot(job,rx,asset)) {
            ESP_LOGE(TAG,"FAIL: private directional asset %u; no fallback",rx);result.phase=HF_ENGINE_FAILED;goto done;
        }
    }
    job->pair=(hf_directional_pair_t){&job->antennas[0].antenna,&job->antennas[1].antenna,
        job->antennas[0].stream,job->antennas[1].stream,HF_FIXTURE_TX_LOSS,HF_FIXTURE_RX_LOSS};
    job->path.hf_gain=diagnostic_gain;job->path.hf_gain_context=job;
    ESP_LOGI(TAG,"DIRECTIONAL private soil/PEC streams verified; TX/RX retained until STOP; fixed inputs, no forecast publication");
    /* Deliberately abort a long-path calculation at three depths. Reusing the
     * same owners/workspace in the following reference sweeps tests recovery.
     * This injection is confined to the opt-in development diagnostic. */
    const unsigned stops[]={1,32,128};
    for(unsigned probe=0;probe<3;probe++) {
        double expected[7];
        if(!hf_fixture_case(&job->fixture,2,&job->path,expected)) { result.phase=HF_ENGINE_FAILED;goto done; }
        const int hour=job->path.hour;
        job->case_start=esp_timer_get_time();job->checkpoints=0;job->deadline=false;
        job->probe_stop=stops[probe];
        result.phase=HF_ENGINE_RUNNING;result.case_index=0;publish(&result);
        int status=hf_port_calculate(&job->path);
        job->probe_stop=0;
        bool ok=status==HF_PORT_DATA_ERROR && job->checkpoints==stops[probe] &&
            job->path.hour==hour && !job->path.hf_abort && !job->deadline && !cancelled();
        ESP_LOGI(TAG,"ABORT_PROBE %u %s checkpoint=%u hour_restored=%d",probe+1,
                 ok?"PASS":"FAIL",job->checkpoints,job->path.hour==hour);
        if(!ok) { result.phase=HF_ENGINE_FAILED;goto done; }
        ++result.abort_probes;publish(&result);vTaskDelay(pdMS_TO_TICKS(250));
    }
#else
    if(job->fixture.directional) { ESP_LOGE(TAG,"FAIL: wrong diagnostic fixture kind");goto done; }
#endif
    unsigned passed=0;
    int64_t maximum=0;
    for(unsigned i=0;i<result.total;i++) {
        double expected[7];
        if(!hf_fixture_case(&job->fixture,i%job->fixture.sample_count,&job->path,expected)) { result.phase=HF_ENGINE_FAILED;break; }
        job->case_start=esp_timer_get_time(); job->checkpoints=0; job->deadline=false;
        result.phase=HF_ENGINE_RUNNING;result.case_index=i+1;publish(&result);
        int status=hf_port_calculate(&job->path);
        int64_t elapsed=esp_timer_get_time()-job->case_start;
        if(elapsed>maximum) maximum=elapsed;
        double actual[]={job->path.distance,job->path.BMUF,job->path.Pr,job->path.SNR,
                         job->path.BCR,job->path.OCR,job->path.OCRs};
        bool matches=status==RTN_P533OK;
        double worst=0;
        for(unsigned j=0;j<7;j++) {
            double error=fabs(actual[j]-expected[j]);
            double tolerance=job->fixture.directional?1e-8:1e-6+fabs(expected[j])*1e-8;
            if(!isfinite(actual[j]) || error>tolerance) matches=false;
            if(error>worst) worst=error;
        }
        ESP_LOGI(TAG,"CASE %u %s status=%d timeout/reserve=%d elapsed_ms=%" PRId64
                 " stack_unused_bytes=%u checkpoints=%u worst_abs=%.9g magnetic_hits=%u magnetic_calculations=%u",
                 i+1,matches?"PASS":"FAIL",status,job->deadline,elapsed/1000,
                 (unsigned)uxTaskGetStackHighWaterMark(NULL),job->checkpoints,worst,
                 job->workspace.magnetic_hits,job->workspace.magnetic_misses);
        result.status=status;result.maximum_ms=(uint32_t)(maximum/1000);
        result.stack_unused_bytes=(unsigned)uxTaskGetStackHighWaterMark(NULL);
        if(!matches) { result.phase=HF_ENGINE_FAILED;break; }
        ++passed;
        result.passed=passed;publish(&result);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    ESP_LOGI(TAG,"DONE passed=%u/%u abort_probes=%u max_ms=%" PRId64 " stack_unused_bytes=%u hits=%" PRIu64
             " loads=%" PRIu64 " internal_free=%u",passed,result.total,result.abort_probes,maximum/1000,
             (unsigned)uxTaskGetStackHighWaterMark(NULL),job->path.hf_ionosphere->hits,job->path.hf_ionosphere->loads,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    if(passed==result.total) result.phase=HF_ENGINE_PASSED;
done:
    if(cancelled()) result.phase=HF_ENGINE_CANCELLED;
    if(file) fclose(file);
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    if(job) {
        hf_coeff_snapshot_close(&job->coefficients);
        for(unsigned i=0;i<3;i++) heap_caps_free(job->coefficient_buffers[i]);
    }
#endif
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
    if(job) for(unsigned rx=0;rx<2;rx++) {
        hf_directional_snapshot_close(&job->antennas[rx]);heap_caps_free(job->antenna_buffers[rx]);
    }
#endif
    heap_caps_free(job);
    if(claimed) hf_asset_service_release_diagnostic();
    publish(&result);
    ESP_LOGI(TAG,"STOP all diagnostic storage released; PSRAM free=%u internal free=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    vTaskDeleteWithCaps(NULL);
}
void hf_diagnostic_start(void)
{
    static bool started;
    if(started) return;
    started=true;
    hf_engine_result_t result={.phase=HF_ENGINE_QUEUED,.total=8};
#ifdef MC_HF_DIRECTIONAL_DIAGNOSTIC
    result.directional=true;
    result.total=16; /* first reference sweep plus retained-owner repeat */
#endif
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    result.real_data=true;
#endif
    publish(&result);
    if(xTaskCreateWithCaps(run_diagnostic,"hf_diagnostic",STACK_BYTES,NULL,1,NULL,
                          MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {
        result.phase=HF_ENGINE_SKIPPED;publish(&result);
        ESP_LOGW(TAG,"Could not start diagnostic task; forecasts remain disabled");
    }
}
