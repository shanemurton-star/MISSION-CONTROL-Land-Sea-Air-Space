#include "maritime_command.h"
#include "maritime_demo.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{ (void)a;(void)p;lv_display_flush_ready(d); }
static void bounds(lv_obj_t *o)
{
 lv_area_t a;lv_obj_get_coords(o,&a);
 if(a.x1<0 || a.y1<0 || a.x2>=1024 || a.y2>=600)
  fprintf(stderr,"Bounds %d %d %d %d %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"box");
 assert(a.x1>=0 && a.y1>=0 && a.x2<1024 && a.y2<600);
 for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i));
}
static void snapshot(lv_obj_t *screen,const char *filename)
{
        // Preview the unchanged shared header around the independently tested content.
        lv_obj_t *header[4];
        const char *labels[]={"MARITIME COMMAND CENTER","GREAT LAKES ONLY  /  SIMULATED DATA",LV_SYMBOL_BARS,LV_SYMBOL_WIFI};
        for(unsigned i=0;i<4;i++) {
            header[i]=lv_label_create(screen);lv_label_set_text(header[i],labels[i]);
            lv_obj_set_style_text_font(header[i],i==1?&lv_font_montserrat_16:&lv_font_montserrat_28,0);
            lv_obj_set_style_text_color(header[i],lv_color_hex(i==1?0xFFB84D:0xF5F9FF),0);
            if(i<2)lv_obj_align(header[i],LV_ALIGN_TOP_MID,0,i==1?38:0);
            else lv_obj_set_pos(header[i],i==2?10:920,10);
        }
        // A detail card must remain above preview chrome, just as in the app.
        if(lv_obj_get_child_count(screen)>5)lv_obj_move_foreground(lv_obj_get_child(screen,1));

        lv_draw_buf_t *snapshot=lv_snapshot_take(screen,LV_COLOR_FORMAT_ARGB8888);assert(snapshot);
        unsigned char *rgba=malloc(1024*600*4);assert(rgba);
        for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){
            const uint8_t *p=snapshot->data+y*snapshot->header.stride+x*4;uint8_t *o=rgba+(y*1024+x)*4;
            o[0]=p[2];o[1]=p[1];o[2]=p[0];o[3]=255;
        }
        unsigned char *png=NULL;size_t length=0;assert(lodepng_encode32(&png,&length,rgba,1024,600)==0);
        FILE *file=fopen(filename,"wb");assert(file);assert(fwrite(png,1,length,file)==length);assert(fclose(file)==0);
        free(png);free(rgba);lv_draw_buf_destroy(snapshot);
        for(unsigned i=0;i<4;i++)lv_obj_delete(header[i]);
    }
int main(int argc,char **argv)
{
 lv_init();lv_display_t *d=lv_display_create(1024,600);
 static uint32_t pixels[1024*20];lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
 assert(maritime_demo_count(5,3)==10);
 assert(maritime_demo_count(5,DEMO_UNDERWAY)==6);
 assert(maritime_demo_count(5,DEMO_WAITING)==2);
 assert(maritime_demo_count(5,DEMO_BERTH)==2);
 for(unsigned i=0;i<5;i++)assert(maritime_demo_count(i,3)==2);
 for(unsigned cycle=0;cycle<30;cycle++) {
  lv_obj_t *screen=lv_screen_active();lv_obj_set_style_bg_color(screen,lv_color_hex(0x081321),0);lv_obj_set_style_pad_all(screen,28,0);lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  maritime_command_create(screen);lv_obj_update_layout(screen);bounds(screen);
  if(cycle==0 && argc>1)snapshot(screen,argv[1]);
  lv_obj_t *root=lv_obj_get_child(screen,0);
  // Exercise every clickable object on the dashboard and every lake vessel row.
  lv_obj_t *targets[32];unsigned count=0;
  for(unsigned i=0;i<lv_obj_get_child_count(root);i++) {
   lv_obj_t *o=lv_obj_get_child(root,i);
   if(lv_obj_has_flag(o,LV_OBJ_FLAG_CLICKABLE))targets[count++]=o;
   for(unsigned j=0;j<lv_obj_get_child_count(o);j++) {
    lv_obj_t *child=lv_obj_get_child(o,j);
    if(lv_obj_has_flag(child,LV_OBJ_FLAG_CLICKABLE))targets[count++]=child;
   }
  }
  assert(count==23);
  for(unsigned i=0;i<count;i++) {
   lv_area_t hit_area;lv_obj_get_coords(targets[i],&hit_area);
   lv_point_t point={(hit_area.x1+hit_area.x2)/2,(hit_area.y1+hit_area.y2)/2};
   if(lv_indev_search_obj(screen,&point)!=targets[i])fprintf(stderr,"Touch target %u at %d,%d missed\n",i,(int)point.x,(int)point.y);
   assert(lv_indev_search_obj(screen,&point)==targets[i]);
   lv_obj_send_event(targets[i],LV_EVENT_SHORT_CLICKED,NULL);
   assert(lv_obj_get_child_count(screen)==2);
   lv_obj_update_layout(screen);bounds(screen);
   lv_obj_t *modal=lv_obj_get_child(screen,-1);
   lv_point_t outside={40,100};assert(lv_indev_search_obj(screen,&outside)==modal);
   // Close is child 2. For a lake, open each of its two sample vessel rows.
   if(lv_obj_get_child_count(modal)==6) {
    for(unsigned r=4;r<6;r++) {
     lv_obj_send_event(lv_obj_get_child(modal,r),LV_EVENT_SHORT_CLICKED,NULL);
     assert(lv_obj_get_child_count(screen)==3);lv_obj_update_layout(screen);bounds(screen);
     lv_obj_t *v=lv_obj_get_child(screen,-1);
     lv_obj_send_event(lv_obj_get_child(v,2),LV_EVENT_SHORT_CLICKED,NULL);
    }
   }
   if(cycle==0 && i==count-1 && argc>2)snapshot(screen,argv[2]);
   if(cycle==0 && i==10 && argc>3)snapshot(screen,argv[3]);
   if(cycle==0 && i==0 && argc>4)snapshot(screen,argv[4]);
   lv_obj_send_event(lv_obj_get_child(modal,2),LV_EVENT_SHORT_CLICKED,NULL);
   assert(lv_obj_get_child_count(screen)==1);
  }
  // Navigating away with an open modal destroys it with its screen.
  lv_obj_send_event(targets[0],LV_EVENT_SHORT_CLICKED,NULL);
  lv_obj_clean(screen);assert(lv_obj_get_child_count(screen)==0);
 }
 puts("Maritime: 30 lifecycle cycles, all 23 touch hit targets, modal capture and nested vessel drilldowns passed.");
 lv_deinit();return 0;
}
