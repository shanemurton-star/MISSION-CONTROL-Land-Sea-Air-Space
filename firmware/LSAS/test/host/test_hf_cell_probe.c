#include "hf_cell_probe.h"
#include "hf_asset_service.h"
#include "hf_pilot_check.h"
#include "hf_service/hf_mock.h"
#include "sd_storage.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *scenario;static char root[1024];
static void (*run)(void *);static void *argument;
static void (*reap)(void *);static bool pressure;
static unsigned allocations,allocation_calls,claims,releases,deletes,delays,leases;
static bool locked,owned;static int64_t clock_us;
static bool is(const char *s) { return !strcmp(scenario,s); }
static void release_idle_cache(void)
{
    hf_cell_probe_invalidate();
    if(reap) { reap(NULL);reap=NULL; }
    assert(!allocations && !locked && !owned);
}
static void assert_same_prediction(const hf_probe_result_t *warm,const hf_probe_result_t *cold)
{
    assert(warm->phase==HF_PROBE_PASSED && cold->phase==HF_PROBE_PASSED);
    assert(warm->engine_status==cold->engine_status && hf_cell_inputs_equal(&warm->request,&cold->request));
    const double a[]={warm->distance_km,warm->bmuf_mhz,warm->snr_db,warm->power_dbw,warm->bcr_percent};
    const double b[]={cold->distance_km,cold->bmuf_mhz,cold->snr_db,cold->power_dbw,cold->bcr_percent};
    for(unsigned i=0;i<5;i++) assert(isfinite(a[i]) && isfinite(b[i]) && fabs(a[i]-b[i])<1e-9);
}
/* Every warm result must equal a fresh SD-backed result for that exact request,
 * not just look plausible or retain the requested metadata. */
static void check_cache_parity(const hf_request_t *base)
{
    for(unsigned i=0;i<16;i++) {
        hf_request_t r=*base;
        r.hour=(i*7)%24;r.year=2026+i%3;
        r.settings.mode=i%2;r.environment.noise=i%4;r.environment.ssn=20+i*9;
        r.settings.watts=i%2?1000:10;r.tx_power_dbkw=i%2?0:-20;
        r.antenna_inputs.tx_loss_tenths=i*3;r.antenna_inputs.rx_loss_tenths=i*7;
        if(i>=8) {
            voacap_settings_t path=r.settings;strcpy(path.grid,i%2?"PM95aa":"GF05aa");
            hf_request_t prepared;
            assert(hf_request_prepare(&path,"EN82fs",0,0,1790812800,3,r.hour,&prepared)==HF_REQUEST_OK);
            r.settings=prepared.settings;r.rx_latitude=prepared.rx_latitude;r.rx_longitude=prepared.rx_longitude;
        }
        assert(hf_cell_validate(&r)==HF_CELL_READY);
        unsigned before=leases,owners=allocations;
        assert(hf_cell_probe_start(&r)==ESP_OK);run(argument);
        hf_probe_result_t warm,cold;hf_cell_probe_copy(&warm);
        assert(warm.phase==HF_PROBE_PASSED && warm.cache_hit && warm.cache_retained);
        assert(leases==before && allocations==owners);
        release_idle_cache();
        assert(hf_cell_probe_start(&r)==ESP_OK);run(argument);hf_cell_probe_copy(&cold);
        assert(!cold.cache_hit && cold.cache_retained && leases>before && allocations==owners);
        assert_same_prediction(&warm,&cold);
    }
    printf("Cache parity PASS: 16 paired warm/cold requests; power, mode, UTC, SSN, noise, loss and destination; tolerance 1e-9\n");
}
size_t heap_caps_get_free_size(unsigned flags)
{ (void)flags;hf_probe_result_t r;hf_cell_probe_copy(&r);return pressure || is("memory") || (is("reserve") && r.phase==HF_PROBE_RUNNING)?0:32*1024*1024; }
size_t heap_caps_get_largest_free_block(unsigned flags) { return heap_caps_get_free_size(flags); }
unsigned uxTaskGetStackHighWaterMark(void *t) { (void)t;return 36000; }
void *heap_caps_malloc(size_t n,unsigned flags)
{ (void)flags;++allocation_calls;if(is("allocation") && allocation_calls==5) return NULL;void *p=malloc(n);if(p) ++allocations;return p; }
void *heap_caps_calloc(size_t n,size_t bytes,unsigned flags)
{ void *p=heap_caps_malloc(n*bytes,flags);if(p) memset(p,0,n*bytes);return p; }
void heap_caps_free(void *p) { if(p) { assert(allocations);--allocations;free(p); } }
int64_t esp_timer_get_time(void) { return clock_us; }
void vTaskDelay(unsigned ticks)
{
    assert(!locked);clock_us+=(int64_t)ticks*1000;hf_probe_result_t r;hf_cell_probe_copy(&r);++delays;
    if(is("loadcancel") && delays==100) hf_cell_probe_cancel();
    if(is("loadstale") && delays==100) hf_cell_probe_invalidate();
    if(r.phase==HF_PROBE_RUNNING) {
        assert(!r.sample_count && !r.snr_db && !r.bcr_percent);
        if((is("batchcancel") && strstr(r.stage,"3/24")) || (is("batchlatecancel") && strstr(r.stage,"23/24"))) hf_cell_probe_cancel();
        if((is("batchstale") && strstr(r.stage,"3/24")) || (is("batchlatestale") && strstr(r.stage,"23/24"))) hf_cell_probe_invalidate();
        if(is("batchdeadline") && strstr(r.stage,"3/24")) clock_us+=21000000;
        if(is("batchbudget")) clock_us+=1000000;
        if(is("runcancel") || (is("warmcancel") && r.cache_hit)) hf_cell_probe_cancel();
        if(is("runstale") || (is("warmstale") && r.cache_hit)) hf_cell_probe_invalidate();
        if(is("rundeadline")) clock_us+=21000000;
    }
    if(is("deadline")) clock_us+=21000000;
}
void vTaskDeleteWithCaps(void *t) { (void)t;hf_probe_result_t r;hf_cell_probe_copy(&r);assert(!locked && !owned && !r.busy);if(allocations) assert(r.cache_retained);++deletes; }
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle,unsigned flags)
{ (void)handle;assert(priority==1 && (flags&MALLOC_CAP_SPIRAM));if(!strcmp(name,"hf_cache_reaper")) { assert(stack==4096);if(is("reapertask")) return 0;reap=fn;return pdPASS; }assert(stack==49152);if(is("task")) return 0;run=fn;argument=arg;return pdPASS; }
esp_err_t hf_asset_service_claim_diagnostic(void)
{ ++claims;if(is("busy")) return ESP_ERR_INVALID_STATE;assert(!owned);owned=true;return ESP_OK; }
void hf_asset_service_release_diagnostic(void)
{ assert(owned);owned=false;++releases;if(is("finishstale")) hf_cell_probe_invalidate();if(is("finishcancel")) hf_cell_probe_cancel(); }
esp_err_t sd_storage_acquire(uint32_t timeout,const char **out)
{ assert(timeout==20 && !locked);if(is("sdtimeout")) return ESP_ERR_TIMEOUT;locked=true;++leases;*out=root;return ESP_OK; }
void sd_storage_release(void) { assert(locked);locked=false; }
int main(int argc,char **argv)
{
    assert(argc==4);scenario=argv[1];
    voacap_settings_t s;voacap_settings_defaults(&s);strcpy(s.grid,"JO00aa");
    hf_request_t request;assert(hf_request_prepare(&s,"EN82fs",0,0,1790812800,3,12,&request)==HF_REQUEST_OK);
    hf_model_settings_defaults(&request.environment);request.environment.configured=1;request.environment.ssn=80;
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    request.antenna_inputs.tx_broadside=37;request.antenna_inputs.rx_broadside=203;
    request.antenna_inputs.tx_loss_tenths=13;request.antenna_inputs.rx_loss_tenths=27;
    if(is("batchcw")) request.settings.mode=1;
    assert(hf_cell_validate(&request)==HF_CELL_READY);
    hf_request_t original=request;
    hf_request_t invalid=request;invalid.settings.mode=2;
    assert(hf_cell_probe_start(&invalid)==ESP_ERR_INVALID_ARG && !claims && !run);
    char temp[]="/private/tmp/mc-hf-cell-XXXXXX";assert(mkdtemp(temp));snprintf(root,sizeof(root),"%s",temp);
    char hf[1024],directories[2][1024],names[5][1024];snprintf(hf,sizeof(hf),"%s/hf",root);assert(!mkdir(hf,0700));
    snprintf(directories[0],sizeof(directories[0]),"%s/coeff-v1",hf);snprintf(directories[1],sizeof(directories[1]),"%s/antenna-pilot-v1",hf);
    assert(!mkdir(directories[0],0700) && !mkdir(directories[1],0700));
    const hf_asset_descriptor_t *a[]={hf_asset_descriptor(18),hf_asset_descriptor(19),hf_asset_descriptor(24),hf_pilot_descriptor(&request,false),hf_pilot_descriptor(&request,true)};
    for(unsigned i=0;i<5;i++) {
        snprintf(names[i],sizeof(names[i]),"%s/%s",directories[i<3?0:1],a[i]->name);
        char input[1024];snprintf(input,sizeof(input),"%s/%s",argv[i<3?3:2],a[i]->name);
        if(i==4 && is("missing")) continue;
        if(i==1 && is("corrupt")) {
            FILE *in=fopen(input,"rb"),*out=fopen(names[i],"wb");assert(in && out);
            int ch;bool first=true;while((ch=fgetc(in))!=EOF) { if(first) { ch^=1;first=false; }assert(fputc(ch,out)!=EOF); }
            assert(!ferror(in));fclose(in);fclose(out);
        } else assert(!symlink(input,names[i]));
    }
    bool batch=!strncmp(scenario,"batch",5);
    esp_err_t status=batch?hf_cell_probe_start_batch(&request):hf_cell_probe_start(&request);
    if(is("busy") || is("task")) assert(status!=ESP_OK);else assert(status==ESP_OK);
    if(run) {
        assert(hf_cell_probe_start(&request)==ESP_ERR_INVALID_STATE);
        if(is("inputchange")) { request.settings.mode=5;request.environment.ssn=0; }
        if(is("queuedcancel")) hf_cell_probe_cancel();if(is("queuedstale")) hf_cell_probe_invalidate();run(argument);
    }
    hf_probe_result_t result;hf_cell_probe_copy(&result);assert(!result.busy && !locked && !owned);
    bool removed=is("sdremoved");
    if(batch) {
        if(is("batchcancel") || is("batchstale") || is("batchdeadline") || is("batchlatecancel") || is("batchlatestale") || is("batchbudget")) {
            assert(result.phase==((is("batchcancel") || is("batchlatecancel"))?HF_PROBE_CANCELLED:(is("batchstale") || is("batchlatestale"))?HF_PROBE_STALE:HF_PROBE_FAILED));
            assert(!result.sample_count && !result.snr_db && !result.cache_retained && !allocations);
        } else {
            assert(result.phase==HF_PROBE_PASSED && result.batch && result.sample_count==HF_PROBE_SAMPLES);
            assert(leases==2917);
            hf_probe_result_t first=result;unsigned before=leases;
            assert(hf_cell_probe_start_batch(&request)==ESP_OK);run(argument);hf_cell_probe_copy(&result);
            assert(result.phase==HF_PROBE_PASSED && result.cache_hit && result.sample_count==HF_PROBE_SAMPLES && leases==before);
            for(unsigned i=0;i<HF_PROBE_SAMPLES;i++) {
                hf_request_t one=request;one.hour=i;
                assert(first.samples[i].hour==one.hour && result.samples[i].hour==one.hour);
                release_idle_cache();
                assert(hf_cell_probe_start(&one)==ESP_OK);run(argument);hf_probe_result_t cold;hf_cell_probe_copy(&cold);
                const hf_probe_sample_t *a=&first.samples[i],*b=&result.samples[i];
                hf_probe_result_t expected=cold;expected.request=one;
                expected.distance_km=a->distance_km;expected.bmuf_mhz=a->bmuf_mhz;expected.snr_db=a->snr_db;expected.power_dbw=a->power_dbw;expected.bcr_percent=a->bcr_percent;
                assert_same_prediction(&expected,&cold);
                assert(fabs(a->snr_db-b->snr_db)<1e-9 && fabs(a->bcr_percent-b->bcr_percent)<1e-9);
                assert(fabs(a->distance_km-b->distance_km)<1e-9 && fabs(a->bmuf_mhz-b->bmuf_mhz)<1e-9 && fabs(a->power_dbw-b->power_dbw)<1e-9);
            }
        }
        release_idle_cache();
        goto cleanup;
    }
    if(removed) {
        assert(result.phase==HF_PROBE_PASSED && result.cache_retained);
        hf_probe_result_t initial=result;unsigned before=leases;
        /* Unlink only our temporary fixture symlinks, never source model files. */
        for(unsigned i=0;i<5;i++) assert(!unlink(names[i]));
        assert(hf_cell_probe_start(&request)==ESP_OK);run(argument);hf_cell_probe_copy(&result);
        assert(result.cache_hit && leases==before);assert_same_prediction(&initial,&result);
        release_idle_cache();
        assert(hf_cell_probe_start(&request)==ESP_OK);run(argument);hf_cell_probe_copy(&result);
        assert(result.phase==HF_PROBE_FAILED && !result.cache_hit && !result.cache_retained && !allocations);
    }
    bool second=is("restart") || is("expired") || is("pressure") || is("rotation") || is("month") || is("warmcancel") || is("warmstale") || is("invalidrestart") || is("warmmode") || is("warmhour");
    if(is("nominal") || second || is("inputchange") || is("reapertask") || is("idleexpiry") || is("parity")) {
        assert(result.phase==HF_PROBE_PASSED && result.engine_status==10 && hf_cell_inputs_equal(&result.request,&original));
        assert(isfinite(result.snr_db) && result.distance_km>0);
        if(is("parity")) { check_cache_parity(&original);hf_cell_probe_copy(&result); }
        if(second) {
            unsigned first_leases=leases;
            double old_snr=result.snr_db;
            uint64_t old=result.generation;request.settings.watts=1000;request.tx_power_dbkw=0;
            if(is("expired")) clock_us+=120000000;
            if(is("invalidrestart")) hf_cell_probe_invalidate();
            if(is("warmmode")) request.settings.mode=1;
            if(is("warmhour")) request.hour=17;
            if(is("pressure")) { assert(reap);pressure=true;reap(NULL);reap=NULL;pressure=false;assert(!allocations); }
            if(is("rotation")) ++request.antenna_inputs.tx_broadside;
            if(is("month")) request.month=11;
            assert(hf_cell_probe_start(&request)==ESP_OK);run(argument);hf_cell_probe_copy(&result);
            assert(result.generation>old && result.request.settings.watts==1000);
            bool warm=is("restart") || is("warmcancel") || is("warmstale") || is("warmmode") || is("warmhour");
            assert(result.cache_hit==warm && (warm?leases==first_leases:leases>first_leases));
            if(is("warmcancel")) assert(result.phase==HF_PROBE_CANCELLED && !allocations);
            else if(is("warmstale")) assert(result.phase==HF_PROBE_STALE && !allocations);
            else if(is("month")) assert(result.phase==HF_PROBE_FAILED && !allocations);
            else { assert(result.phase==HF_PROBE_PASSED);if(is("restart")) assert(fabs(result.snr_db-old_snr-10)<1e-6); }
        }
        if(is("idleexpiry")) { assert(reap);reap(NULL);reap=NULL;hf_cell_probe_copy(&result);assert(!allocations && !result.cache_retained && clock_us>=120000000); }
        if(result.phase==HF_PROBE_PASSED) { hf_cell_probe_invalidate();hf_cell_probe_copy(&result);assert(result.phase==HF_PROBE_STALE); }
    } else if(is("queuedstale") || is("loadstale") || is("runstale") || is("finishstale")) assert(result.phase==HF_PROBE_STALE);
    else if(is("queuedcancel") || is("loadcancel") || is("runcancel") || is("finishcancel")) assert(result.phase==HF_PROBE_CANCELLED);
    else if(is("busy") || is("task") || is("memory")) assert(result.phase==HF_PROBE_DEFERRED);
    else assert(result.phase==HF_PROBE_FAILED);
    if(reap) { reap(NULL);reap=NULL; }
    assert(!allocations && !locked && !owned && releases==(is("busy")?0:claims));
    assert(deletes>=(run?(second?2U:1U):0U));
cleanup:
    assert(!allocations && !locked && !owned && releases==(is("busy")?0:claims));
    for(unsigned i=0;i<5;i++) if(!removed && !(i==4 && is("missing"))) assert(!unlink(names[i]));
    assert(!rmdir(directories[0]) && !rmdir(directories[1]) && !rmdir(hf) && !rmdir(root));
    printf("Saved cell %s PASS: leases=%u; generations, cleanup and input isolation checked\n",scenario,leases);
}
