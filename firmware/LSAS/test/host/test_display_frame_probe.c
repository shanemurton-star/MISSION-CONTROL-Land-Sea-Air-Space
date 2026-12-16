#include "display_frame_probe.h"
#include "esp_lcd_mipi_dsi.h"
#include "nvs.h"
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static uint16_t frames[3][1024*600],before[1024*600];
static int create_result,get_result,draw_result,draw_calls,get_calls;
static const void *last_pixels;
static int last_rect[4];
static esp_lcd_panel_handle_t last_panel;
static int64_t fake_time=12345000;
int64_t esp_timer_get_time(void){return fake_time;}
static int commit_result;
static const char fixture_key[]="fixture";
static const uint8_t fixture_value[]={1,2,3,4};
esp_err_t __real_nvs_set_blob(nvs_handle_t handle,const char *key,const void *value,size_t length)
{assert(handle==77&&key==fixture_key&&value==fixture_value&&length==4);assert(display_frame_probe_stats().blob_active==1);fake_time+=33000;return commit_result;}
esp_err_t __wrap_nvs_set_blob(nvs_handle_t,const char *,const void *,size_t);
esp_err_t __real_nvs_commit(nvs_handle_t handle)
{assert(handle==77);assert(display_frame_probe_stats().commits_active==1);fake_time+=22000;return commit_result;}
esp_err_t __wrap_nvs_commit(nvs_handle_t handle);
esp_err_t __real_esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t bus,
    const esp_lcd_dpi_panel_config_t *config,esp_lcd_panel_handle_t *panel)
{(void)bus;(void)config;if(create_result==ESP_OK && panel)*panel=(void *)42;return create_result;}
esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t panel,uint32_t count,void **first,...)
{
    assert(panel==(void *)42&&count==3);get_calls++;if(get_result!=ESP_OK)return get_result;
    *first=frames[0];va_list args;va_start(args,first);*va_arg(args,void **)=frames[1];*va_arg(args,void **)=frames[2];va_end(args);return ESP_OK;
}
esp_err_t __real_esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel,int x,int y,int right,int bottom,const void *pixels)
{draw_calls++;last_panel=panel;last_pixels=pixels;last_rect[0]=x;last_rect[1]=y;last_rect[2]=right;last_rect[3]=bottom;return draw_result;}
esp_err_t __wrap_esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t,const esp_lcd_dpi_panel_config_t *,esp_lcd_panel_handle_t *);
esp_err_t __wrap_esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t,int,int,int,int,const void *);
static void submit(unsigned i)
{assert(__wrap_esp_lcd_panel_draw_bitmap((void *)42,0,0,1024,600,frames[i])==draw_result);}
int main(void)
{
    esp_lcd_panel_handle_t panel=NULL;
    esp_lcd_dpi_panel_config_t config={.in_color_format=LCD_COLOR_FMT_RGB565,.num_fbs=3,.video_timing={1024,600}};
    create_result=-7;assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==-7&&get_calls==0);
    create_result=ESP_OK;config.in_color_format=LCD_COLOR_FMT_RGB888;
    assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==ESP_OK&&get_calls==0);
    config.in_color_format=LCD_COLOR_FMT_RGB565;config.num_fbs=2;
    assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==ESP_OK&&get_calls==0);
    config.num_fbs=3;config.video_timing.h_size=800;
    assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==ESP_OK&&get_calls==0);
    config.video_timing.h_size=1024;get_result=-8;
    assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==ESP_OK&&get_calls==1);
    get_result=ESP_OK;assert(__wrap_esp_lcd_new_panel_dpi(NULL,&config,&panel)==ESP_OK&&get_calls==2);
    submit(0);display_frame_probe_stats_t s=display_frame_probe_stats();
    assert(s.accepted==1&&s.sampled==1&&!s.white_candidates);
    for(unsigned i=0;i<1024*600;i++)frames[1][i]=0xFFFF;
    memcpy(before,frames[1],sizeof(before));submit(1);s=display_frame_probe_stats();
    assert(s.white_candidates==1&&s.last_white_samples==64&&s.last_white_buffer==1&&s.last_white_ms==12345);
    assert(!memcmp(before,frames[1],sizeof(before)));
    for(unsigned i=0;i<1024*600;i++)frames[2][i]=0x001F;submit(2);
    assert(display_frame_probe_stats().white_candidates==1);
    draw_result=-9;submit(1);s=display_frame_probe_stats();assert(s.errors==1&&s.white_candidates==1&&s.accepted==3);
    draw_result=ESP_OK;
    /* Unowned/partial/null/wrong-panel data must never be read. */
    void *tiny=malloc(1);assert(tiny);
    assert(__wrap_esp_lcd_panel_draw_bitmap(panel,0,0,1024,600,tiny)==ESP_OK);
    assert(__wrap_esp_lcd_panel_draw_bitmap(panel,0,0,1,1,tiny)==ESP_OK);
    assert(__wrap_esp_lcd_panel_draw_bitmap((void *)88,0,0,1024,600,tiny)==ESP_OK);
    assert(__wrap_esp_lcd_panel_draw_bitmap(panel,0,0,1024,600,NULL)==ESP_OK);
    assert(last_pixels==NULL&&last_panel==panel&&last_rect[2]==1024&&last_rect[3]==600);
    free(tiny);s=display_frame_probe_stats();assert(s.sampled==3&&s.accepted==5);
    for(unsigned i=0;i<10000;i++)submit(0);
    s=display_frame_probe_stats();assert(s.sampled==10003&&s.white_candidates==1&&s.errors==1);
    assert(draw_calls==10008);
    assert(__wrap_nvs_commit(77)==ESP_OK);commit_result=-5;
    assert(__wrap_nvs_commit(77)==-5);s=display_frame_probe_stats();
    assert(s.commits==2&&s.commit_errors==1&&!s.commits_active&&s.last_commit_duration_ms==22);
    commit_result=ESP_OK;assert(__wrap_nvs_set_blob(77,fixture_key,fixture_value,4)==ESP_OK);
    commit_result=-6;assert(__wrap_nvs_set_blob(77,fixture_key,fixture_value,4)==-6);
    s=display_frame_probe_stats();assert(s.blob_saves==2&&s.blob_errors==1&&!s.blob_active&&s.last_blob_duration_ms==33);
    puts("Display probe PASS: exact forwarding, known framebuffer bounds, format guards, dark/white/blue, errors, immutable buffers and 10000 submissions");
}
