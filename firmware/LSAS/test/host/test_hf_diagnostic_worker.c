/* Run each scenario in a fresh process: the production start is once/boot. */
#include "hf_diagnostic.h"
#include "hf_asset_service.h"
#include "hf_pilot_check.h"
#include "hf_service/hf_mock.h"
#include "sd_storage.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *scenario;
static char root[1024];
static void (*worker)(void *);
static void *argument;
static unsigned tasks,allocations,allocation_calls,leases,deleted,claims,releases,delays;
static bool locked,owned;
static int64_t clock_us;
static bool is(const char *name) { return !strcmp(scenario,name); }
size_t heap_caps_get_free_size(unsigned flags)
{
    hf_engine_result_t result;hf_diagnostic_copy(&result);
    if(is("memory") || (is("reserve") && result.phase==HF_ENGINE_RUNNING)) return 0;
    (void)flags;return 32*1024*1024;
}
size_t heap_caps_get_largest_free_block(unsigned flags) { return heap_caps_get_free_size(flags); }
unsigned uxTaskGetStackHighWaterMark(void *task) { (void)task;return 36000; }
void *heap_caps_malloc(size_t bytes,unsigned flags)
{
    (void)flags;++allocation_calls;
    if(is("allocation") && allocation_calls==3) return NULL; /* Fail after an earlier asset is owned. */
    void *p=malloc(bytes);if(p) ++allocations;return p;
}
void *heap_caps_calloc(size_t n,size_t bytes,unsigned flags)
{ void *p=heap_caps_malloc(n*bytes,flags);if(p) memset(p,0,n*bytes);return p; }
void heap_caps_free(void *p) { if(p) { assert(allocations);--allocations;free(p); } }
int64_t esp_timer_get_time(void) { return clock_us; }
void vTaskDelay(unsigned ticks)
{
    assert(!locked);clock_us+=(int64_t)ticks*1000;
    hf_engine_result_t result;hf_diagnostic_copy(&result);
    if(result.phase==HF_ENGINE_LOADING) {
        ++delays;
        if(is("loadcancel") && delays==5) hf_diagnostic_cancel();
        if(is("indexcancel") && delays==100) hf_diagnostic_cancel();
        if(is("deadline")) clock_us+=21000000;
    }
    if(is("runcancel") && result.phase==HF_ENGINE_RUNNING) hf_diagnostic_cancel();
    if(result.phase==HF_ENGINE_RUNNING && result.case_index>=9) {
        if(is("repeatcancel")) hf_diagnostic_cancel();
        if(is("rundeadline")) clock_us+=21000000;
    }
}
void vTaskDeleteWithCaps(void *task)
{ (void)task;assert(!allocations && !locked && !owned);++deleted; }
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,
                       void *arg,unsigned priority,void *handle,unsigned flags)
{
    (void)name;(void)handle;assert(stack==49152 && priority==1 && (flags&MALLOC_CAP_SPIRAM));
    ++tasks;if(is("task")) return 0;worker=fn;argument=arg;return pdPASS;
}
esp_err_t hf_asset_service_claim_diagnostic(void)
{ ++claims;if(is("busy")) return ESP_ERR_INVALID_STATE;assert(!owned);owned=true;return ESP_OK; }
void hf_asset_service_release_diagnostic(void) { assert(owned);owned=false;++releases; }
esp_err_t sd_storage_acquire(uint32_t timeout,const char **out)
{
    assert(timeout==20 && !locked);
    if(is("sdtimeout")) return ESP_ERR_TIMEOUT;
    locked=true;++leases;*out=root;return ESP_OK;
}
void sd_storage_release(void) { assert(locked);locked=false; }
int main(int argc,char **argv)
{
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    assert(argc==4);
#else
    assert(argc==3);scenario=argv[1];
#endif
    scenario=argv[1];
    char temp[]="/private/tmp/mc-hf-worker-XXXXXX";assert(mkdtemp(temp));
    char hf[1024],directory[1024],names[2][1024];
    snprintf(root,sizeof(root),"%s",temp);snprintf(hf,sizeof(hf),"%s/hf",temp);
    snprintf(directory,sizeof(directory),"%s/hf/antenna-pilot-v1",temp);
    assert(!mkdir(hf,0700) && !mkdir(directory,0700));
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    char coeff_dir[1024],coeff_names[3][1024];
    snprintf(coeff_dir,sizeof(coeff_dir),"%s/hf/coeff-v1",temp);assert(!mkdir(coeff_dir,0700));
    const unsigned ids[]={18,19,HF_ASSET_COUNT-1};
    for(unsigned i=0;i<3;i++) {
        const hf_asset_descriptor_t *a=hf_asset_descriptor(ids[i]);
        snprintf(coeff_names[i],sizeof(coeff_names[i]),"%s/%s",coeff_dir,a->name);
        char input[1024];snprintf(input,sizeof(input),"%s/%s",argv[3],a->name);
        if(i==1 && is("coeffmissing")) continue;
        if(i==1 && is("coeffcorrupt")) {
            FILE *in=fopen(input,"rb"),*out=fopen(coeff_names[i],"wb");assert(in && out);
            int c;bool first=true;while((c=fgetc(in))!=EOF) { if(first) { c^=1;first=false; }assert(fputc(c,out)!=EOF); }
            assert(!ferror(in));fclose(in);fclose(out);
        } else assert(!symlink(input,coeff_names[i]));
    }
#endif
    hf_request_t request={.band=3,.frequency_mhz=14.1};voacap_settings_defaults(&request.settings);
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    for(unsigned rx=0;rx<2;rx++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,rx);assert(asset);
        snprintf(names[rx],sizeof(names[rx]),"%s/%s",directory,asset->name);
        char input[1024];snprintf(input,sizeof(input),"%s/%s",argv[2],asset->name);
        if(rx && is("missing")) continue;
        if(rx && is("corrupt")) {
            FILE *f=fopen(input,"rb"),*out=fopen(names[rx],"wb");assert(f && out);
            int c;bool first=true;while((c=fgetc(f))!=EOF) { if(first) { c^=1;first=false; }assert(fputc(c,out)!=EOF); }
            assert(!ferror(f));fclose(f);fclose(out);
        } else assert(!symlink(input,names[rx]));
    }
    hf_diagnostic_start();hf_diagnostic_start();assert(tasks==1);
    if(is("queuedcancel")) hf_diagnostic_cancel();
    if(worker) worker(argument);
    hf_engine_result_t result;hf_diagnostic_copy(&result);
    assert(result.directional && result.total==16 && !allocations && !locked && !owned);
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    assert(result.real_data);
#endif
    if(is("nominal")) assert(result.phase==HF_ENGINE_PASSED && result.passed==16 && result.abort_probes==3 && leases>0);
    else if(is("queuedcancel") || is("loadcancel") || is("indexcancel") || is("runcancel") || is("repeatcancel")) assert(result.phase==HF_ENGINE_CANCELLED);
    else if(is("task") || is("memory") || is("busy")) assert(result.phase==HF_ENGINE_SKIPPED);
    else assert(result.phase==HF_ENGINE_FAILED);
    if(is("repeatcancel") || is("rundeadline")) assert(result.passed==8 && result.abort_probes==3);
    assert(deleted==(worker?1U:0U));
    assert(releases==(claims && !is("busy")?1U:0U));
    for(unsigned rx=0;rx<2;rx++) if(!(rx && is("missing"))) assert(!unlink(names[rx]));
#ifdef MC_HF_REAL_DATA_DIAGNOSTIC
    for(unsigned i=0;i<3;i++) if(!(i==1 && is("coeffmissing"))) assert(!unlink(coeff_names[i]));
    assert(!rmdir(coeff_dir));
#endif
    assert(!rmdir(directory) && !rmdir(hf) && !rmdir(temp));
    printf("Worker %s PASS: phase=%d cases=%u leases=%u; all owners released\n",scenario,result.phase,result.passed,leases);
}
