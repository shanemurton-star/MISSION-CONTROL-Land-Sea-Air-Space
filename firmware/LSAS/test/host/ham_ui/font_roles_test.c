#include "lvgl.h"
#include "mission_home.h"
#include "ham_overview.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
 lv_init();const lv_font_t *fonts[]={&mission_hero_font,&mission_header_font,&mission_label_font,&mission_value_font,&mission_clock_font,&mission_footer_font,&mission_status_font,&ui_metric_font,&ui_dense_font,&ham_title_font,&ham_header_font,&ham_clock_font};
 const uint32_t extras[]={0xB0,0xB1,0xE9,0xF1,0xFC,0x2013,0x2014,0x2026,0x2212};bool extended=argc>1&&!strcmp(argv[1],"extended");
 assert(ham_title_font.dsc==mission_value_font.dsc&&ham_header_font.dsc==mission_header_font.dsc&&ham_clock_font.dsc==mission_header_font.dsc);
 for(unsigned i=0;i<12;i++){
  for(unsigned c=32;c<127;c++){lv_font_glyph_dsc_t glyph={0};assert(lv_font_get_glyph_dsc(fonts[i],&glyph,c,0));assert(!glyph.is_placeholder&&glyph.resolved_font==fonts[i]);assert(glyph.box_h<=fonts[i]->line_height);}
  if(extended)for(unsigned j=0;j<sizeof(extras)/sizeof(extras[0]);j++){lv_font_glyph_dsc_t glyph={0};assert(lv_font_get_glyph_dsc(fonts[i],&glyph,extras[j],0));assert(!glyph.is_placeholder&&glyph.resolved_font==fonts[i]);assert(glyph.box_h<=fonts[i]->line_height);}
 }
 lv_point_t size;lv_text_get_size(&size,"MISSION CONTROL",&mission_header_font,0,0,2000,LV_TEXT_FLAG_NONE);printf("Shared font roles PASS: 12 roles (3 shared-storage compatibility names), ASCII%s, bounded glyph heights; native title width %d px\n",extended?", degree/accent/minus/dash/ellipsis":"",size.x);lv_deinit();return 0;
}
