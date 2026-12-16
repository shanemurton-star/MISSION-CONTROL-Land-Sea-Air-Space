/* Execute the actual ESP loader/scheduler with fault-injected SD/heap APIs. */
#define ESP_PLATFORM 1
#define recovery_art_place worker_art_place
#define recovery_art_live_bytes worker_art_live_bytes
#include "../../../main/recovery_art.c"
#include <assert.h>
#include <stdarg.h>

size_t art_test_dma_free = 256U*1024U;
unsigned art_test_pixel_failures;
static int64_t now_us;
static unsigned acquisitions, releases, task_starts, busy_count;
static bool held;
static const char *card_root;
static void (*during_acquire)(void);
static char last_log[512];
int64_t esp_timer_get_time(void) { return now_us; }
void art_test_log(const char *tag, const char *format, ...) {
  (void)tag; va_list ap; va_start(ap,format);
  vsnprintf(last_log,sizeof(last_log),format,ap); va_end(ap);
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) { static int mutex; return &mutex; }
int xSemaphoreTake(SemaphoreHandle_t s,TickType_t ticks) { (void)s;(void)ticks;return pdTRUE; }
void xSemaphoreGive(SemaphoreHandle_t s) { (void)s; }
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle,unsigned caps) {
  (void)fn;(void)name;(void)arg;(void)handle;
  assert(stack==4096&&priority==1&&caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));task_starts++;return pdPASS;
}
void vTaskDelay(unsigned ms) { (void)ms;assert(!"Tests step the worker explicitly"); }
esp_err_t sd_storage_acquire(uint32_t timeout,const char **root) {
  assert(timeout==10&&!held);acquisitions++;
  if(busy_count){busy_count--;return ESP_ERR_TIMEOUT;}
  held=true;*root=card_root;
  if(during_acquire){void(*callback)(void)=during_acquire;during_acquire=NULL;callback();}
  return ESP_OK;
}
void sd_storage_release(void) { assert(held);held=false;releases++; }
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p) { (void)a;(void)p;lv_display_flush_ready(d); }
static bool shown(lv_obj_t *root,const char *text) {
  if(lv_obj_has_flag(root,LV_OBJ_FLAG_HIDDEN))return false;
  if(lv_obj_check_type(root,&lv_label_class)&&strstr(lv_label_get_text(root),text))return true;
  for(unsigned i=0;i<lv_obj_get_child_count(root);i++)if(shown(lv_obj_get_child(root,i),text))return true;
  return false;
}
static void gui(void) { lv_tick_inc(201);lv_timer_handler(); }
static void advance(unsigned ms) { now_us+=(int64_t)ms*1000; }
static void clean(void) { lv_obj_clean(lv_screen_active());assert(!held&&!worker_art_live_bytes()); }
static void replace_page(void) {
  lv_obj_clean(lv_screen_active());assert(!worker_art_live_bytes());
  worker_art_place(lv_screen_active(),"aircraft_0",0,0,580,190);
}
int main(int argc,char **argv) {
  assert(argc==2);card_root=argv[1];lv_init();lv_display_t *display=lv_display_create(1024,600);
  static uint32_t buf[1024*24];lv_display_set_buffers(display,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display,flush);
  /* A single ten-ms SD timeout must recover without leaving the dossier. */
  busy_count=1;worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);one_job();gui();
  assert(shown(lv_screen_active(),"SD busy")&&!held&&strstr(last_log,"sd_busy"));
  unsigned calls=acquisitions;advance(999);one_job();assert(acquisitions==calls);
  advance(1);one_job();gui();assert(worker_art_live_bytes()>0&&!shown(lv_screen_active(),"queued"));
  assert(strstr(last_log,"loaded key=aircraft_20 attempt=2"));clean();
  /* Keep the transport/DMA reserve: retry later instead of lowering the guard. */
  art_test_dma_free=16U*1024U;calls=acquisitions;
  worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);one_job();gui();
  assert(acquisitions==calls&&shown(lv_screen_active(),"Memory busy"));
  art_test_dma_free=32U*1024U;advance(1000);one_job();gui();assert(worker_art_live_bytes()>0);clean();
  art_test_pixel_failures=1;worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);one_job();gui();
  assert(shown(lv_screen_active(),"Memory busy")&&!held&&!worker_art_live_bytes());
  advance(1000);one_job();gui();assert(worker_art_live_bytes()>0);clean();
  /* Repeated contention backs off, and another ready client is not starved. */
  busy_count=1;worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);
  worker_art_place(lv_screen_active(),"aircraft_0",0,200,580,190);one_job();one_job();
  assert(worker_art_live_bytes()>0);advance(1000);one_job();gui();clean();
  busy_count=20;worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);
  for(unsigned i=0;i<8;i++) { calls=acquisitions;one_job();assert(acquisitions==calls+1);
    unsigned delay=i==0?1000:i==1?2000:i==2?4000:i==3?8000:15000;
    advance(delay-1);one_job();assert(acquisitions==calls+1);advance(1);
  }
  one_job();gui();assert(!worker_art_live_bytes()&&shown(lv_screen_active(),"Resources; reopen"));
  calls=acquisitions;advance(60000);one_job();assert(acquisitions==calls);clean();busy_count=0;
  /* Closing cancels retries; late old-page I/O never paints a reused slot. */
  busy_count=1;worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);one_job();
  clean();calls=acquisitions;advance(60000);one_job();assert(acquisitions==calls);
  worker_art_place(lv_screen_active(),"aircraft_20",0,0,580,190);during_acquire=replace_page;one_job();
  assert(!worker_art_live_bytes());one_job();gui();assert(worker_art_live_bytes()>0);clean();
  /* Actual missing/corrupt files give a precise permanent result, without hammering SD. */
  const char *keys[]={"not_present","bad_crc"};const char *messages[]={"File missing","Asset invalid"};
  for(unsigned i=0;i<2;i++) {
    worker_art_place(lv_screen_active(),keys[i],0,0,580,190);one_job();gui();
    assert(shown(lv_screen_active(),messages[i])&&!worker_art_live_bytes()&&!held);
    calls=acquisitions;advance(60000);one_job();assert(acquisitions==calls);clean();
  }
  assert(task_starts==1&&releases>0);lv_deinit();
  puts("ESP artwork worker PASS: SD-busy retry, intact DMA reserve, PSRAM retry, capped backoff and terminal exhaustion, client fairness, page-close cancellation, stale-generation rejection and precise missing/CRC errors.");
}
