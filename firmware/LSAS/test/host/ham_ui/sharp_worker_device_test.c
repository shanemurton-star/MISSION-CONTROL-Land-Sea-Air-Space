#define ESP_PLATFORM 1
#define sharp_map_metrics device_map_metrics
#define sharp_map_attach device_map_attach
#define sharp_map_set device_map_set
#define sharp_map_ready device_map_ready
#define sharp_map_fallback device_map_fallback
#define sharp_map_draw device_map_draw
#define sharp_map_status_label device_map_status_label
#define sharp_map_status_prefix device_map_status_prefix
#define sharp_map_status device_map_status
#define sharp_map_require_editorial_world device_map_require_editorial_world
#include "../../../main/sharp_map.c"
#include <assert.h>
#include <stdarg.h>
size_t art_test_dma_free=32U*1024U;
unsigned art_test_pixel_failures;
static int64_t now_us;
static const char *card_root;
static unsigned starts,held;
static bool task_failure,sd_failure;
static void(*during_storage)(void);
static sharp_map_view_t *replacement;
int64_t esp_timer_get_time(void){return now_us;}
void art_test_log(const char *tag,const char *fmt,...){(void)tag;(void)fmt;}
int xTaskCreateWithCaps(void(*fn)(void*),const char *name,unsigned stack,void *arg,unsigned pri,void *handle,unsigned caps){
 (void)fn;(void)name;(void)arg;(void)handle;starts++;
 assert(stack==8192&&pri==1&&caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));return task_failure?0:pdPASS;
}
unsigned uxTaskGetStackHighWaterMark(void *p){(void)p;return 4096;}
void vTaskDelay(unsigned t){now_us+=(int64_t)t*1000;}
esp_err_t sd_storage_acquire(uint32_t timeout,const char **root){assert(timeout==40&&!held);if(sd_failure)return ESP_ERR_TIMEOUT;held=1;*root=card_root;if(during_storage){void(*cb)(void)=during_storage;during_storage=NULL;cb();}return ESP_OK;}
void sd_storage_release(void){assert(held);held=0;}
uint32_t sd_storage_generation(void){return 1;}
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){(void)a;(void)p;lv_display_flush_ready(d);}
static void tick(unsigned ms){now_us+=(int64_t)ms*1000;lv_tick_inc(ms);lv_timer_handler();}
static sharp_map_view_t *open_map(void){
 lv_obj_t *owner=lv_obj_create(lv_screen_active());lv_obj_set_size(owner,640,280);
 sharp_map_view_t *v=sharp_map_attach(owner,SHARP_WORLD,640,280,LV_EVENT_DRAW_MAIN);assert(v);sharp_map_set(v,0,0,1,1);return v;
}
static void replace_during_io(void){lv_obj_clean(lv_screen_active());replacement=open_map();}
int main(int argc,char **argv){assert(argc==2);card_root=argv[1];lv_init();lv_display_t*d=lv_display_create(1024,600);static uint32_t buf[1024*24];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
 /* Real ESP branch: 32 KiB internal/DMA is below the old 96 KiB worker gate.
  * Allocation now uses an explicit PSRAM stack; complete actual SD tile I/O. */
 sharp_map_view_t*v=open_map();assert(running&&starts==1);tick(150);worker_step();tick(150);assert(sharp_map_ready(v)&&!held&&v->front);
 lv_obj_clean(lv_screen_active());assert(!atomic_load(&frame_bytes));
 /* New pages retain responsive recovery and release both frame leases. */
 for(unsigned i=0;i<20;i++){v=open_map();tick(150);worker_step();tick(150);assert(sharp_map_ready(v));sharp_map_set(v,-80,-40,2,2);tick(150);worker_step();tick(150);assert(sharp_map_ready(v));lv_obj_clean(lv_screen_active());assert(!held&&!atomic_load(&frame_bytes));}
 /* Closing during old worker I/O must not publish to the replacement view. */
 v=open_map();during_storage=replace_during_io;tick(150);worker_step();assert(replacement&&!sharp_map_ready(replacement));tick(150);worker_step();tick(150);assert(sharp_map_ready(replacement));lv_obj_clean(lv_screen_active());assert(!held&&!atomic_load(&frame_bytes));
 /* SD contention is bounded and resolves without replacing the page. */
 sd_failure=true;catalog_ready=false;v=open_map();tick(150);worker_step();tick(150);assert(!sharp_map_ready(v));sd_failure=false;tick(5100);worker_step();tick(150);assert(sharp_map_ready(v));lv_obj_clean(lv_screen_active());
 /* A transient DMA read shortage cannot blacklist the valid editorial pack. */
 sharp_cache_clear(&cache,release);catalog_ready=false;art_test_dma_free=16U*1024U;
 v=open_map();tick(150);worker_step();tick(150);assert(!sharp_map_ready(v)&&!editorial_rejected&&strstr(sharp_map_status(v),"MEMORY BUSY"));
 art_test_dma_free=32U*1024U;tick(5100);worker_step();tick(150);assert(sharp_map_ready(v)&&atomic_load(&editorial_pack)&&!editorial_rejected);lv_obj_clean(lv_screen_active());
 /* Failed task creation retries at GUI scheduling deadlines then terminates.
  * Reopening grants a new bounded attempt budget, not an eternal queue. */
 running=false;task_failure=true;v=open_map();for(unsigned i=0;i<8;i++)tick(5100);assert(worker_attempts==6&&!running);lv_obj_clean(lv_screen_active());task_failure=false;v=open_map();assert(running);tick(150);worker_step();tick(150);assert(sharp_map_ready(v));lv_obj_clean(lv_screen_active());
 sharp_cache_clear(&cache,release);release(catalog);catalog=NULL;lv_deinit();puts("ESP SD map worker PASS: low-internal-memory startup, PSRAM stack, actual tiles, zoom geometry, 20 page lifecycles, SD recovery, late closed-page rejection, transient manifest memory recovery, finite task retries and page-reopen recovery.");
}
