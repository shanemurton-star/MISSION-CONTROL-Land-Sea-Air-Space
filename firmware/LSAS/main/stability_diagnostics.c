#include "ui_delay_history.h"
#include "stability_diagnostics.h"
#include "wifi_rx_ownership.h"
#include "wifi_tx_backpressure.h"
#include "network_gate.h"
#include "ui_stall_watch.h"
#include "display_frame_probe.h"
#include "sdkconfig.h"
#include <inttypes.h>
#include <stdio.h>
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "lvgl.h"

#define HEARTBEAT_MS 100U
#define REPORT_US (60LL * 1000000LL)

static const char *TAG = "stability";
static int64_t last_heartbeat_us;
static int64_t last_report_us;
static uint32_t max_ui_delay_ms;
static uint32_t window_ui_delay_ms;
static ui_delay_history_t recent_history;
void stability_diagnostics_recent(uint32_t out[60],unsigned *count)
{ui_delay_history_copy(&recent_history,out,count);}
static bool started;
static uint32_t failed_allocations;
static uint32_t last_failed_size;
static uint32_t last_failed_caps;
static uint32_t reported_failed_allocations;
static size_t sampled_internal_min = SIZE_MAX;
static size_t sampled_byte_internal_min = SIZE_MAX;
static int64_t sampled_min_at_us;
static size_t sampled_min_largest;
static const char *sampled_min_owner = "IDLE";
static int64_t refresh_started_us;
static uint32_t window_refresh_ms;
static uint32_t max_refresh_ms;
static ui_page_t current_page;
static ui_page_t rendering_page;
static ui_render_phase_t pending_render_phase;
static ui_render_phase_t rendering_phase;
static ui_render_peak_t window_render_peak;
static uint32_t band_activity_first_frame_peak_ms;
static uint32_t focused_render_peak[2],focused_render_frames[2];
static uint32_t band_activity_steady_peak_ms;
/* Only these atomic 32-bit mirrors cross from LVGL to the timer task. Never
 * dereference LVGL objects, take its mutex, or inspect task stacks there. */
static uint32_t watch_heartbeat_ms, watch_page, watch_drawer;
static uint32_t watch_render_ms, watch_rendering;
static esp_timer_handle_t stall_timer;
static ui_stall_watch_t stall_watch;

void stability_diagnostics_set_drawer(bool open)
{
    __atomic_store_n(&watch_drawer, open ? 1U : 0U, __ATOMIC_RELAXED);
    ESP_LOGI(TAG, "ui_drawer open=%u page=%lu", open ? 1U : 0U,
             (unsigned long)__atomic_load_n(&watch_page, __ATOMIC_RELAXED));
}

static void report_ui_stall(void *arg)
{
    (void)arg;
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t beat = __atomic_load_n(&watch_heartbeat_ms, __ATOMIC_RELAXED);
    static uint32_t reported_white;
    display_frame_probe_stats_t frames=display_frame_probe_stats();
    static uint32_t reported_blobs;
    if(frames.blob_saves!=reported_blobs) {
        ESP_LOGI(TAG,"flash_blob_save total=%lu errors=%lu active=%lu at_ms=%lu duration_ms=%lu",
                 (unsigned long)frames.blob_saves,(unsigned long)frames.blob_errors,
                 (unsigned long)frames.blob_active,(unsigned long)frames.last_blob_ms,
                 (unsigned long)frames.last_blob_duration_ms);
        reported_blobs=frames.blob_saves;
    }
    static uint32_t reported_commits;
    if(frames.commits!=reported_commits) {
        ESP_LOGI(TAG,"flash_commit total=%lu errors=%lu active=%lu at_ms=%lu duration_ms=%lu",
                 (unsigned long)frames.commits,(unsigned long)frames.commit_errors,
                 (unsigned long)frames.commits_active,(unsigned long)frames.last_commit_ms,
                 (unsigned long)frames.last_commit_duration_ms);
        reported_commits=frames.commits;
    }
    if(frames.white_candidates!=reported_white) {
        ESP_LOGW(TAG,"display_white_candidate total=%lu at_ms=%lu samples=%lu/64 buffer=%lu",
                 (unsigned long)frames.white_candidates,(unsigned long)frames.last_white_ms,
                 (unsigned long)frames.last_white_samples,(unsigned long)frames.last_white_buffer);
        reported_white=frames.white_candidates;
    }
    ui_stall_event_t event = ui_stall_watch_poll(&stall_watch, now, beat);
    if (event == UI_STALL_QUIET) return;
    uint32_t page = __atomic_load_n(&watch_page, __ATOMIC_RELAXED);
    uint32_t drawer = __atomic_load_n(&watch_drawer, __ATOMIC_RELAXED);
    if (event == UI_STALL_RECOVERED) {
        ESP_LOGW(TAG, "ui_stall_recovered page=%lu drawer=%lu",
                 (unsigned long)page, (unsigned long)drawer);
        return;
    }
    uint32_t rendering = __atomic_load_n(&watch_rendering, __ATOMIC_ACQUIRE);
    uint32_t render_ms = __atomic_load_n(&watch_render_ms, __ATOMIC_RELAXED);
    ESP_LOGW(TAG, "ui_stall gap_ms=%lu page=%lu drawer=%lu rendering=%lu render_age_ms=%lu",
             (unsigned long)(now - beat), (unsigned long)page, (unsigned long)drawer,
             (unsigned long)rendering, (unsigned long)(rendering ? now - render_ms : 0));
}

void stability_diagnostics_set_ui_page(ui_page_t page)
{
    current_page = (unsigned)page < UI_PAGE_COUNT ? page : UI_PAGE_OTHER;
    __atomic_store_n(&watch_page, (uint32_t)current_page, __ATOMIC_RELAXED);
    pending_render_phase = UI_RENDER_FIRST_FRAME;
}

void stability_diagnostics_mark_map_install(void)
{
    if (pending_render_phase != UI_RENDER_FIRST_FRAME)
        pending_render_phase = UI_RENDER_MAP_INSTALL;
}

static void display_refresh_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_REFR_START) {
        refresh_started_us = esp_timer_get_time();
        __atomic_store_n(&watch_render_ms, (uint32_t)(refresh_started_us / 1000), __ATOMIC_RELAXED);
        __atomic_store_n(&watch_rendering, 1U, __ATOMIC_RELEASE);
        rendering_page = current_page;
        rendering_phase = pending_render_phase;
        pending_render_phase = UI_RENDER_STEADY;
    } else if (lv_event_get_code(event) == LV_EVENT_REFR_READY && refresh_started_us) {
        uint32_t elapsed = (uint32_t)((esp_timer_get_time() - refresh_started_us) / 1000);
        refresh_started_us = 0;
        __atomic_store_n(&watch_rendering, 0U, __ATOMIC_RELEASE);
        if (elapsed > window_refresh_ms) window_refresh_ms = elapsed;
        if (elapsed > max_refresh_ms) max_refresh_ms = elapsed;
        ui_render_record_peak(&window_render_peak, elapsed, esp_timer_get_time(),
                              rendering_page, rendering_phase);
        if(rendering_page==UI_PAGE_SIGNAL_REACH || rendering_page==UI_PAGE_SATELLITES) {
            unsigned index=rendering_page==UI_PAGE_SIGNAL_REACH?0:1;
            focused_render_frames[index]++;
            if(elapsed>focused_render_peak[index]) focused_render_peak[index]=elapsed;
        }
        if(rendering_page==UI_PAGE_LIVE_SPOTS) {
            uint32_t *peak=rendering_phase==UI_RENDER_FIRST_FRAME ?
                &band_activity_first_frame_peak_ms : &band_activity_steady_peak_ms;
            if(elapsed>*peak) *peak=elapsed;
        }
    }
}

static void IRAM_ATTR allocation_failed(size_t size, uint32_t caps, const char *function_name)
{
    (void)function_name;
    /* This runs inside the allocator, potentially from a low-level context.
     * Never log, allocate, lock, or walk heaps here. Read counters later. */
    __atomic_store_n(&last_failed_size, (uint32_t)size, __ATOMIC_RELAXED);
    __atomic_store_n(&last_failed_caps, caps, __ATOMIC_RELAXED);
    __atomic_add_fetch(&failed_allocations, 1, __ATOMIC_RELAXED);
}

uint32_t stability_diagnostics_max_ui_delay_ms(void)
{
    return max_ui_delay_ms;
}

static void heartbeat(lv_timer_t *timer)
{
    (void)timer;
    int64_t now = esp_timer_get_time();
    int64_t gap_ms = (now - last_heartbeat_us) / 1000;
    uint32_t delay_ms = gap_ms > HEARTBEAT_MS ? gap_ms - HEARTBEAT_MS : 0;
    last_heartbeat_us = now;
    __atomic_store_n(&watch_heartbeat_ms, (uint32_t)(now / 1000), __ATOMIC_RELAXED);
    if (delay_ms > max_ui_delay_ms) max_ui_delay_ms = delay_ms;
    if (delay_ms > window_ui_delay_ms) window_ui_delay_ms = delay_ms;
    ui_delay_history_add(&recent_history,now,delay_ms);
    /* This is the observed total at heartbeat samples, not the allocator's
     * sum of independent per-heap historical minima (nor a true instant min).
     * A blocked UI can miss short dips; retain allocation-failure reporting. */
    size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    if (internal_free < sampled_internal_min) {
        sampled_internal_min = internal_free;
        sampled_min_at_us = now;
        sampled_min_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        /* Gate owners are static labels, not transient request buffers. This
         * is context near the sample, not attribution of an allocation. */
        sampled_min_owner = network_gate_owner();
    }
    size_t byte_internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (byte_internal_free < sampled_byte_internal_min) sampled_byte_internal_min = byte_internal_free;
    if (now - last_report_us < REPORT_US) return;
    last_report_us = now;
    for(unsigned i=0;i<2;i++) {
        if(focused_render_frames[i]) ESP_LOGI(TAG,"page_render page=%s window_frames=%lu window_peak=%lums",
            i?"SATELLITES":"SIGNAL_REACH",(unsigned long)focused_render_frames[i],(unsigned long)focused_render_peak[i]);
        focused_render_frames[i]=focused_render_peak[i]=0;
    }
    if(band_activity_first_frame_peak_ms || band_activity_steady_peak_ms)
        ESP_LOGI(TAG,"band_activity_render first_frame_peak=%ums steady_peak=%ums",
                 (unsigned)band_activity_first_frame_peak_ms,(unsigned)band_activity_steady_peak_ms);
    /* Once per minute; no SD writes, scans, heap integrity walk, or allocation.
     * The heartbeat exposes blocked LVGL work but cannot measure touch hardware
     * sampling or input-to-visible-feedback latency. */
    ESP_LOGI(TAG, "uptime=%" PRId64 "s ui_delay_window=%" PRIu32
             "ms ui_delay_max=%" PRIu32 "ms refresh_window=%" PRIu32
             "ms refresh_max=%" PRIu32 "ms internal_free=%u internal_heap_min_sum=%u"
             " internal_sampled_min=%u"
             " internal_largest=%u psram_free=%u psram_largest=%u rx_rejections=%" PRIu32,
             now / 1000000, window_ui_delay_ms, max_ui_delay_ms,
             window_refresh_ms, max_refresh_ms, (unsigned)internal_free,
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)sampled_internal_min,
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
             wifi_rx_ownership_rejections());
    window_ui_delay_ms = 0;
    window_refresh_ms = 0;
    display_frame_probe_stats_t frames=display_frame_probe_stats();
    ESP_LOGI(TAG,"display_frames accepted=%lu sampled=%lu submit_errors=%lu white_candidates=%lu",
             (unsigned long)frames.accepted,(unsigned long)frames.sampled,
             (unsigned long)frames.errors,(unsigned long)frames.white_candidates);
    static const char *const pages[UI_PAGE_COUNT] = {"OTHER", "SPLASH", "HOME", "HAM", "WEATHER",
        "APRS", "POTA", "AIRCRAFT", "SATELLITES", "SOLAR", "SIGNAL_REACH", "LOGBOOK", "CONTACT",
        "MARITIME", "LIVE_SPOTS", "MY_POTA", "HF_FORECAST"};
    static const char *const phases[] = {"STEADY", "FIRST_FRAME", "MAP_INSTALL"};
    ESP_LOGI(TAG, "render_peak page=%s phase=%s duration=%" PRIu32 "ms at=%" PRId64 "ms",
             pages[window_render_peak.page], phases[window_render_peak.phase],
             window_render_peak.elapsed_ms, window_render_peak.at_us / 1000);
    window_render_peak = (ui_render_peak_t){0};
    ESP_LOGI(TAG, "memory_low_context at=%" PRId64 "ms owner=%s byte_internal_min=%u"
             " byte_largest_at_total_low=%u gate_waiters=%" PRIu32,
             sampled_min_at_us / 1000, sampled_min_owner,
             (unsigned)sampled_byte_internal_min, (unsigned)sampled_min_largest,
             network_gate_waiting());
    uint32_t failures = __atomic_load_n(&failed_allocations, __ATOMIC_RELAXED);
    if (failures != reported_failed_allocations) {
        ESP_LOGW(TAG, "allocation_failures=%lu last_size=%lu last_caps=0x%08lx"
                 " (best-effort sample; includes recoverable attempts)",
                 (unsigned long)failures,
                 (unsigned long)__atomic_load_n(&last_failed_size, __ATOMIC_RELAXED),
                 (unsigned long)__atomic_load_n(&last_failed_caps, __ATOMIC_RELAXED));
        reported_failed_allocations = failures;
    }
    static uint32_t reported_tx_backpressure;
    uint32_t tx_backpressure=wifi_tx_backpressure_count();
    if(tx_backpressure!=reported_tx_backpressure) {
        ESP_LOGW(TAG,"wifi_tx_backpressure=%lu (packet allocation failures returned to network stack)",(unsigned long)tx_backpressure);
        reported_tx_backpressure=tx_backpressure;
    }
}

void stability_diagnostics_log_boot(void)
{
    esp_err_t hook = heap_caps_register_failed_alloc_callback(allocation_failed);
    if (hook != ESP_OK) ESP_LOGW(TAG, "Allocation failure hook unavailable: %s", esp_err_to_name(hook));
    const esp_app_desc_t *app = esp_app_get_description();
    char identity[17];
    for (unsigned i = 0; i < 8; ++i)
        snprintf(identity + i * 2, 3, "%02x", app->app_elf_sha256[i]);
    const esp_partition_t *running=esp_ota_get_running_partition();
    const esp_partition_t *selected=esp_ota_get_boot_partition();
    ESP_LOGI(TAG,"app_running=%s address=0x%lx selected_boot=%s address=0x%lx",
      running?running->label:"unknown",running?(unsigned long)running->address:0UL,
      selected?selected->label:"unknown",selected?(unsigned long)selected->address:0UL);
    ESP_LOGI(TAG, "build=%s idf=%s elf=%s reset_reason=%d",
             app->version, app->idf_ver, identity, (int)esp_reset_reason());
#if CONFIG_LCD_DSI_ISR_CACHE_SAFE
    ESP_LOGI(TAG,"display_cache_safe=1 (DSI/DMA interrupts run during flash cache pauses)");
#else
    ESP_LOGW(TAG,"display_cache_safe=0");
#endif
}

void stability_diagnostics_log_memory(const char *phase)
{
    ESP_LOGI(TAG, "memory_checkpoint phase=%s uptime=%" PRId64 "ms"
             " internal_free=%u byte_internal_free=%u byte_largest=%u psram_free=%u",
             phase ? phase : "UNKNOWN", esp_timer_get_time() / 1000,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void stability_diagnostics_start(void)
{
    if (started) return;
    last_heartbeat_us = last_report_us = esp_timer_get_time();
    sampled_internal_min = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    sampled_byte_internal_min = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    sampled_min_at_us = last_heartbeat_us;
    sampled_min_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    sampled_min_owner = network_gate_owner();
    lv_display_t *display = lv_display_get_default();
    if (display) {
        lv_display_add_event_cb(display, display_refresh_event, LV_EVENT_REFR_START, NULL);
        lv_display_add_event_cb(display, display_refresh_event, LV_EVENT_REFR_READY, NULL);
    }
    started = lv_timer_create(heartbeat, HEARTBEAT_MS, NULL) != NULL;
    if (!started) ESP_LOGW(TAG, "Could not create UI heartbeat");
    else {
        __atomic_store_n(&watch_heartbeat_ms, (uint32_t)(last_heartbeat_us / 1000), __ATOMIC_RELAXED);
        const esp_timer_create_args_t args = {
            .callback = report_ui_stall, .name = "ui_stall",
            .dispatch_method = ESP_TIMER_TASK, .skip_unhandled_events = true,
        };
        esp_err_t error = esp_timer_create(&args, &stall_timer);
        if (error == ESP_OK) error = esp_timer_start_periodic(stall_timer, 1000000);
        if (error != ESP_OK) {
            ESP_LOGW(TAG, "Independent UI stall reporting unavailable: %s", esp_err_to_name(error));
            if (stall_timer) { esp_timer_delete(stall_timer); stall_timer = NULL; }
        }
    }
}
