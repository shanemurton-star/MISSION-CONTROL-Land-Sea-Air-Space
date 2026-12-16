/* Observe, never alter, the existing RGB565 display submission path. Only
 * sample addresses confirmed by the public DPI framebuffer API. */
#include "display_frame_probe.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_timer.h"
#include "nvs.h"
#include <stddef.h>
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#if !CONFIG_BSP_LCD_COLOR_FORMAT_RGB565 || CONFIG_BSP_LCD_DPI_BUFFER_NUMS != 3
#error "Re-audit display probe for changed framebuffer format/count"
#endif
#endif

static esp_lcd_panel_handle_t armed_panel;
static const uint16_t *framebuffers[3];
static display_frame_probe_stats_t stats;
#define LOAD(field) __atomic_load_n(&stats.field, __ATOMIC_RELAXED)
#define STORE(field,value) __atomic_store_n(&stats.field,(value),__ATOMIC_RELAXED)
#define INCREMENT(field) __atomic_add_fetch(&stats.field,1U,__ATOMIC_RELAXED)

esp_err_t __real_esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t bus,
    const esp_lcd_dpi_panel_config_t *config, esp_lcd_panel_handle_t *panel);
esp_err_t __wrap_esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t bus,
    const esp_lcd_dpi_panel_config_t *config, esp_lcd_panel_handle_t *panel)
{
    esp_err_t result=__real_esp_lcd_new_panel_dpi(bus,config,panel);
    if(result!=ESP_OK || !config || !panel || !*panel ||
       config->in_color_format!=LCD_COLOR_FMT_RGB565 || config->num_fbs!=3 ||
       config->video_timing.h_size!=1024 || config->video_timing.v_size!=600) return result;
    /* This application creates one panel at startup; keep its addresses
     * immutable after publishing them to the renderer. */
    if(__atomic_load_n(&armed_panel,__ATOMIC_ACQUIRE))return result;
    void *buffers[3]={0};
    if(esp_lcd_dpi_panel_get_frame_buffer(*panel,3,&buffers[0],&buffers[1],&buffers[2])==ESP_OK &&
       buffers[0] && buffers[1] && buffers[2]) {
        for(unsigned i=0;i<3;i++)framebuffers[i]=buffers[i];
        __atomic_store_n(&armed_panel,*panel,__ATOMIC_RELEASE);
    }
    return result;
}

esp_err_t __real_esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel,
    int x1,int y1,int x2,int y2,const void *pixels);
esp_err_t __wrap_esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel,
    int x1,int y1,int x2,int y2,const void *pixels)
{
    bool sample=panel && panel==__atomic_load_n(&armed_panel,__ATOMIC_ACQUIRE) &&
                x1==0 && y1==0 && x2==1024 && y2==600;
    unsigned index=3,white=0;
    if(sample)for(unsigned i=0;i<3;i++)if(pixels==framebuffers[i]){index=i;break;}
    if(index<3) {
        const uint16_t *data=pixels;
        for(unsigned row=0;row<8;row++)for(unsigned col=0;col<8;col++) {
            uint16_t value=data[(row*599U/7U)*1024U+col*1023U/7U];
            if((value>>11)>=29 && ((value>>5)&63)>=58 && (value&31)>=29)white++;
        }
    }
    /* Exact arguments, return value and buffer lifetime stay with the driver. */
    esp_err_t result=__real_esp_lcd_panel_draw_bitmap(panel,x1,y1,x2,y2,pixels);
    if(sample) {
        if(result==ESP_OK) {
            INCREMENT(accepted);
            if(index<3) {
                INCREMENT(sampled);
                if(white>=60) {
                    STORE(last_white_ms,(uint32_t)(esp_timer_get_time()/1000));
                    STORE(last_white_samples,white); STORE(last_white_buffer,index);
                    INCREMENT(white_candidates);
                }
            }
        } else INCREMENT(errors);
    }
    return result;
}

esp_err_t __real_nvs_commit(nvs_handle_t handle);
esp_err_t __real_nvs_set_blob(nvs_handle_t handle,const char *key,const void *value,size_t length);
esp_err_t __wrap_nvs_set_blob(nvs_handle_t handle,const char *key,const void *value,size_t length)
{
    uint32_t began=(uint32_t)(esp_timer_get_time()/1000);
    INCREMENT(blob_active);
    /* NVS may write flash during set_blob itself, before commit. Do not log
     * keys, values, handles or credentials; observe duration/result only. */
    esp_err_t result=__real_nvs_set_blob(handle,key,value,length);
    STORE(last_blob_ms,began);
    STORE(last_blob_duration_ms,(uint32_t)(esp_timer_get_time()/1000)-began);
    if(result!=ESP_OK)INCREMENT(blob_errors);
    INCREMENT(blob_saves);
    __atomic_sub_fetch(&stats.blob_active,1U,__ATOMIC_RELAXED);
    return result;
}
esp_err_t __wrap_nvs_commit(nvs_handle_t handle)
{
    uint32_t began=(uint32_t)(esp_timer_get_time()/1000);
    INCREMENT(commits_active);
    esp_err_t result=__real_nvs_commit(handle);
    STORE(last_commit_ms,began);
    STORE(last_commit_duration_ms,(uint32_t)(esp_timer_get_time()/1000)-began);
    if(result!=ESP_OK)INCREMENT(commit_errors);
    INCREMENT(commits);
    __atomic_sub_fetch(&stats.commits_active,1U,__ATOMIC_RELAXED);
    return result;
}

display_frame_probe_stats_t display_frame_probe_stats(void)
{
    return (display_frame_probe_stats_t){.accepted=LOAD(accepted),.errors=LOAD(errors),
        .sampled=LOAD(sampled),.white_candidates=LOAD(white_candidates),
        .last_white_ms=LOAD(last_white_ms),.last_white_samples=LOAD(last_white_samples),
        .last_white_buffer=LOAD(last_white_buffer),.commits=LOAD(commits),
        .commit_errors=LOAD(commit_errors),.commits_active=LOAD(commits_active),
        .last_commit_ms=LOAD(last_commit_ms),.last_commit_duration_ms=LOAD(last_commit_duration_ms),
        .blob_saves=LOAD(blob_saves),.blob_errors=LOAD(blob_errors),.blob_active=LOAD(blob_active),
        .last_blob_ms=LOAD(last_blob_ms),.last_blob_duration_ms=LOAD(last_blob_duration_ms)};
}
