#include "hf_mock.h"
#include "hf_asset_service.h"
#include "hf_asset_verifier.h"
#include "sd_storage.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>

static char root[]="/private/tmp/mc-hf-service-XXXXXX";
static void (*pending)(void *);
static void *pending_argument;
static unsigned allocations,locks,reads,delays,deleted,lock_timeouts;
static size_t memory=100000;
static int64_t clock_us;
static bool task_fail,storage_fail,low_after_delay,timeout_after_delay;
static bool calloc_fail,malloc_fail;
static unsigned cancel_at_delay;
size_t heap_caps_get_free_size(unsigned flags) { return flags&MALLOC_CAP_SPIRAM?32*1024*1024:memory; }
size_t heap_caps_get_largest_free_block(unsigned flags) { (void)flags;return 32*1024*1024; }
void *heap_caps_calloc(size_t count,size_t size,unsigned flags)
{ (void)flags; if(calloc_fail) return NULL; void *data=calloc(count,size); if(data) ++allocations; return data; }
void *heap_caps_malloc(size_t size,unsigned flags)
{ (void)flags; if(malloc_fail) return NULL; void *data=malloc(size); if(data) ++allocations; return data; }
void heap_caps_free(void *data) { if(data) { assert(allocations); --allocations; free(data); } }
int64_t esp_timer_get_time(void) { return clock_us; }
void vTaskDelay(unsigned ticks)
{
    assert(!locks); ++delays; clock_us+=ticks*1000;
    if(low_after_delay) memory=100;
    if(timeout_after_delay) clock_us+=200000000LL;
    if(cancel_at_delay && delays>=cancel_at_delay) hf_asset_service_cancel();
}
void vTaskDeleteWithCaps(void *task) { assert(!task && !locks && !allocations); ++deleted; }
int xTaskCreateWithCaps(void (*function)(void *),const char *name,unsigned stack,
    void *argument,unsigned priority,void *handle,unsigned flags)
{
    assert(name && stack==12288 && priority==1 && !handle && (flags&MALLOC_CAP_SPIRAM));
    if(task_fail) return 0;
    assert(!pending); pending=function; pending_argument=argument; return pdPASS;
}
esp_err_t sd_storage_acquire(uint32_t timeout,const char **directory)
{
    assert(timeout==20 && !locks);
    if(storage_fail) return ESP_ERR_INVALID_STATE;
    if(lock_timeouts) { --lock_timeouts; return ESP_ERR_TIMEOUT; }
    ++locks; ++reads; *directory=root; return ESP_OK;
}
void sd_storage_release(void) { assert(locks==1); --locks; }
static void run(void)
{
    assert(pending); void (*function)(void *)=pending; pending=NULL;
    function(pending_argument); assert(!locks && !allocations);
}
static void expect(hf_data_status_t status)
{ hf_data_result_t result; hf_asset_service_copy(&result); assert(result.status==status); }

int main(int argc,char **argv)
{
    assert(argc==3 && argv[1][0]=='/' && argv[2][0]=='/' && mkdtemp(root));
    assert(hf_asset_service_verify(0)==ESP_ERR_INVALID_ARG);
    assert(hf_asset_service_verify(13)==ESP_ERR_INVALID_ARG);
    assert(hf_asset_service_verify(10)==ESP_OK);
    assert(hf_asset_service_verify(10)==ESP_ERR_INVALID_STATE);
    run(); expect(HF_DATA_MISSING);
    assert(hf_asset_service_verify(10)==ESP_OK); hf_asset_service_cancel(); run(); expect(HF_DATA_CANCELLED);
    storage_fail=true; assert(hf_asset_service_verify(10)==ESP_OK); run(); expect(HF_DATA_STORAGE_ERROR); storage_fail=false;
    task_fail=true; assert(hf_asset_service_verify(10)==ESP_ERR_NO_MEM); expect(HF_DATA_WORKER_ERROR); task_fail=false;
    char directory[256]; snprintf(directory,sizeof(directory),"%s/hf",root); assert(!mkdir(directory,0700));
    snprintf(directory,sizeof(directory),"%s/hf/coeff-v1",root); assert(!mkdir(directory,0700));
    unsigned assets[]={18,19,24};
    for(unsigned i=0;i<3;i++) {
        char source[1024],target[512]; const char *name=hf_asset_descriptor(assets[i])->name;
        snprintf(source,sizeof(source),"%s/%s",argv[1],name);
        snprintf(target,sizeof(target),"%s/%s",directory,name); assert(!symlink(source,target));
    }
    lock_timeouts=3; assert(hf_asset_service_verify(10)==ESP_OK); run(); expect(HF_DATA_VERIFIED);
    hf_data_result_t result; hf_asset_service_copy(&result);
    assert(result.percent==100 && result.files_verified==3 && !lock_timeouts && delays>100);
    assert(hf_asset_service_check_snapshot(0)==ESP_ERR_INVALID_ARG);
    assert(hf_asset_service_check_snapshot(13)==ESP_ERR_INVALID_ARG);
    assert(hf_asset_service_check_snapshot(10)==ESP_OK);
    assert(hf_asset_service_verify(10)==ESP_ERR_INVALID_STATE);
    run();expect(HF_DATA_SNAPSHOT_PASSED);hf_asset_service_copy(&result);
    assert(result.files_verified==3 && result.percent==100 && result.snapshot_fof2>0 && result.snapshot_m3000>0);
    assert(hf_asset_service_check_snapshot(10)==ESP_OK);hf_asset_service_cancel();run();expect(HF_DATA_CANCELLED);
    cancel_at_delay=delays+10;assert(hf_asset_service_check_snapshot(10)==ESP_OK);run();expect(HF_DATA_CANCELLED);cancel_at_delay=0;
    unsigned copied_chunks=0;
    for(unsigned i=0;i<3;i++) copied_chunks+=(hf_asset_descriptor(assets[i])->bytes+4095)/4096;
    /* Copy yields per chunk plus every fourth checkpoint. Stop in private
     * hashing only AFTER all three buffers exist; cleanup must release all. */
    cancel_at_delay=delays+copied_chunks+(copied_chunks+3)/4+20;
    assert(hf_asset_service_check_snapshot(10)==ESP_OK);run();expect(HF_DATA_CANCELLED);cancel_at_delay=0;
    low_after_delay=true;assert(hf_asset_service_check_snapshot(10)==ESP_OK);run();expect(HF_DATA_MEMORY_LOW);low_after_delay=false;memory=100000;
    timeout_after_delay=true;assert(hf_asset_service_check_snapshot(10)==ESP_OK);run();expect(HF_DATA_TIMEOUT);timeout_after_delay=false;
    malloc_fail=true;assert(hf_asset_service_check_snapshot(10)==ESP_OK);run();expect(HF_DATA_MEMORY_LOW);malloc_fail=false;
    task_fail=true;assert(hf_asset_service_check_snapshot(10)==ESP_ERR_NO_MEM);expect(HF_DATA_MEMORY_LOW);task_fail=false;
    low_after_delay=true; assert(hf_asset_service_verify(10)==ESP_OK); run(); expect(HF_DATA_MEMORY_LOW);
    low_after_delay=false; memory=100000;
    timeout_after_delay=true; assert(hf_asset_service_verify(10)==ESP_OK); run(); expect(HF_DATA_TIMEOUT);
    timeout_after_delay=false;
    unsigned prior_reads=reads;
    assert(hf_asset_service_test_antenna()==ESP_OK);
    assert(hf_asset_service_verify(10)==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_test_antenna()==ESP_ERR_INVALID_STATE);
    run(); expect(HF_DATA_ANTENNA_PASSED);
    hf_asset_service_copy(&result); assert(result.percent==100 && result.files_verified==72 && reads==prior_reads);
    assert(hf_asset_service_test_antenna()==ESP_OK); hf_asset_service_cancel(); run(); expect(HF_DATA_CANCELLED);
    low_after_delay=true; assert(hf_asset_service_test_antenna()==ESP_OK); run(); expect(HF_DATA_MEMORY_LOW);
    low_after_delay=false; memory=100000;
    timeout_after_delay=true; assert(hf_asset_service_test_antenna()==ESP_OK); run(); expect(HF_DATA_TIMEOUT);
    timeout_after_delay=false;
    task_fail=true; assert(hf_asset_service_test_antenna()==ESP_ERR_NO_MEM); expect(HF_DATA_WORKER_ERROR); task_fail=false;
    calloc_fail=true; assert(hf_asset_service_test_antenna()==ESP_ERR_NO_MEM); expect(HF_DATA_WORKER_ERROR); calloc_fail=false;
    malloc_fail=true; assert(hf_asset_service_test_antenna()==ESP_ERR_NO_MEM); expect(HF_DATA_WORKER_ERROR); malloc_fail=false;
    memory=100; assert(hf_asset_service_test_antenna()==ESP_ERR_NO_MEM); expect(HF_DATA_WORKER_ERROR); memory=100000;
    assert(!allocations && !pending);
    assert(reads==prior_reads);
    hf_request_t request={.band=3,.frequency_mhz=14.1,.tx_latitude=0,.tx_longitude=0,.rx_latitude=0,.rx_longitude=10};
    request.settings.tx_height_m=request.settings.rx_height_m=10;
    hf_antenna_settings_defaults(&request.antenna_inputs);request.antenna_inputs.configured=1;
    request.antenna_inputs.tx_ground=1;request.antenna_inputs.rx_ground=2;
    request.antenna_inputs.tx_broadside=90;request.antenna_inputs.rx_broadside=270;
    request.antenna_inputs.tx_loss_tenths=15;request.antenna_inputs.rx_loss_tenths=23;
    assert(hf_asset_service_check_pilot(NULL)==ESP_ERR_INVALID_ARG);
    hf_request_t bad=request;bad.frequency_mhz=7.1;
    assert(hf_asset_service_check_pilot(&bad)==ESP_ERR_INVALID_ARG);
    assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_MISSING);
    assert(hf_asset_service_check_pilot(&request)==ESP_OK);hf_asset_service_cancel();run();expect(HF_DATA_CANCELLED);
    snprintf(directory,sizeof(directory),"%s/hf/antenna-pilot-v1",root);assert(!mkdir(directory,0700));
    for(unsigned side=0;side<2;side++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&request,side!=0);
        char source[1024],target[512];snprintf(source,sizeof(source),"%s/%s",argv[2],asset->name);
        snprintf(target,sizeof(target),"%s/%s",directory,asset->name);assert(!symlink(source,target));
    }
    hf_request_t saved=request;lock_timeouts=3;
    assert(hf_asset_service_check_pilot(&request)==ESP_OK);
    assert(hf_asset_service_claim_diagnostic()==ESP_ERR_INVALID_STATE);
    hf_asset_service_release_diagnostic(); /* Must not release someone else's job. */
    assert(hf_asset_service_verify(10)==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_test_antenna()==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_check_pilot(&request)==ESP_ERR_INVALID_STATE);
    request.antenna_inputs.tx_broadside=0; /* Worker must not reread caller's inputs. */
    run();expect(HF_DATA_PILOT_PASSED);hf_asset_service_copy(&result);
    assert(result.percent==100 && result.files_verified==2 && !lock_timeouts);
    assert(result.check_id && result.elapsed_ms>1000 && result.completed_at>0);
    assert(result.pilot_request.antenna_inputs.tx_broadside==90);
    assert(fabs(result.pilot_tx.gross[0]-result.pilot_tx.net[0]-1.5)<1e-12);
    assert(fabs(result.pilot_rx.gross[0]-result.pilot_rx.net[0]-2.3)<1e-12);
    request=saved;
    cancel_at_delay=delays+650;assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_CANCELLED);cancel_at_delay=0;
    hf_asset_service_copy(&result);assert(result.files_verified==1 && result.pilot_tx.net[0]==0 && result.pilot_rx.net[0]==0);
    storage_fail=true;assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_STORAGE_ERROR);storage_fail=false;
    low_after_delay=true;assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_MEMORY_LOW);
    low_after_delay=false;memory=100000;
    timeout_after_delay=true;assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_TIMEOUT);timeout_after_delay=false;
    malloc_fail=true;assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_MEMORY_LOW);malloc_fail=false;
    task_fail=true;assert(hf_asset_service_check_pilot(&request)==ESP_ERR_NO_MEM);task_fail=false;
    calloc_fail=true;assert(hf_asset_service_check_pilot(&request)==ESP_ERR_NO_MEM);calloc_fail=false;
    memory=100;assert(hf_asset_service_check_pilot(&request)==ESP_ERR_NO_MEM);memory=100000;
    assert(!allocations && !pending);
    const hf_asset_descriptor_t *rx_asset=hf_pilot_descriptor(&request,true);
    hf_data_result_t before_claim;hf_asset_service_copy(&before_claim);
    assert(hf_asset_service_claim_diagnostic()==ESP_OK);
    assert(hf_asset_service_claim_diagnostic()==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_check_pilot(&request)==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_verify(10)==ESP_ERR_INVALID_STATE);
    assert(hf_asset_service_test_antenna()==ESP_ERR_INVALID_STATE);
    hf_asset_service_copy(&result);assert(!memcmp(&result,&before_claim,sizeof(result)));
    hf_asset_service_release_diagnostic();hf_asset_service_release_diagnostic();
    char rx_target[512],rx_source[1024];snprintf(rx_target,sizeof(rx_target),"%s/%s",directory,rx_asset->name);
    assert(!unlink(rx_target));snprintf(rx_source,sizeof(rx_source),"%s/%s",argv[2],rx_asset->name);
    FILE *source=fopen(rx_source,"rb"),*corrupt=fopen(rx_target,"wb");assert(source && corrupt);
    int first=fgetc(source);assert(first!=EOF && fputc(first^1,corrupt)!=EOF);
    unsigned char chunk[4096];size_t count;
    while((count=fread(chunk,1,sizeof(chunk),source))) assert(fwrite(chunk,1,count,corrupt)==count);
    assert(!ferror(source));fclose(source);assert(!fclose(corrupt));
    assert(hf_asset_service_check_pilot(&request)==ESP_OK);run();expect(HF_DATA_CORRUPT);
    hf_asset_service_copy(&result);assert(result.files_verified==1 && result.pilot_tx.net[0]==0 && result.pilot_rx.net[0]==0);
    for(unsigned side=0;side<2;side++) {
        char target[512];snprintf(target,sizeof(target),"%s/%s",directory,hf_pilot_descriptor(&request,side!=0)->name);assert(!unlink(target));
    }
    assert(!rmdir(directory));snprintf(directory,sizeof(directory),"%s/hf/coeff-v1",root);
    for(unsigned i=0;i<3;i++) {
        char target[512]; snprintf(target,sizeof(target),"%s/%s",directory,hf_asset_descriptor(assets[i])->name); assert(!unlink(target));
    }
    assert(!rmdir(directory)); snprintf(directory,sizeof(directory),"%s/hf",root); assert(!rmdir(directory)); assert(!rmdir(root));
    printf("HF SD worker: verified month and private TX/RX pilots, %u lock leases, %u cleaned-up tasks; snapshots/busy/missing/cancel/storage/task/memory/timeout passed.\n",reads,deleted);
}
