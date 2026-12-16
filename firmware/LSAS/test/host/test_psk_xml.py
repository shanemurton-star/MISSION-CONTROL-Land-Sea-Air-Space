#!/usr/bin/env python3
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2]
src=(root/'main/radio_spots_service.c').read_text()
def fn(name):
 m=re.search(r'^static\s+[^\n]*\b'+name+r'\([^;]*?\)\s*\{',src,re.M);assert m,name
 i=src.index('{',m.start())+1;d=1
 while d:d+=(src[i]=='{')-(src[i]=='}');i+=1
 return src[m.start():i]
pre=r'''
#include "radio_spots_service.h"
#include "radio_spots_xml.h"
#include "radio_band_activity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define ESP_ERR_INVALID_RESPONSE 0x108
static float distance_miles(const char *s){(void)s;return 0;}
static float bearing_degrees(const char *s){(void)s;return 0;}
'''
body=r'''
int main(void){
 radio_spots_snapshot_t s={0};
 char empty[]="<?xml version=\"1.0\"?><receptionReports currentSeconds=\"123\"></receptionReports>";
 assert(parse_xml(empty,&s)==ESP_OK&&s.activity_complete&&!s.total_reports&&!s.spot_count);
 char bom[]="\xef\xbb\xbf<receptionReports/>";memset(&s,0,sizeof(s));assert(parse_xml(bom,&s)==ESP_OK);
 char self[]="<receptionReports/>";memset(&s,0,sizeof(s));assert(parse_xml(self,&s)==ESP_OK&&s.activity_complete);
 char comment[]="<receptionReports><!-- <receptionReport senderCallsign=\"FAKE\"/> --></receptionReports>";memset(&s,0,sizeof(s));assert(parse_xml(comment,&s)==ESP_OK&&!s.total_reports);
 char reports[]="<receptionReports><receptionReport\n receiverCallsign=\"W1AW\" senderCallsign=\"K8ABC\" senderLocator=\"EN82\" frequency=\"14074000\" mode=\"FT8\" sNR=\"-10\" flowStartSeconds=\"1800000000\"/></receptionReports>";
 memset(&s,0,sizeof(s));assert(parse_xml(reports,&s)==ESP_OK&&s.total_reports==1&&s.spot_count==1&&s.mode_counts[0]==1&&!strcmp(s.spots[0].sender,"K8ABC")&&s.band_counts[5]==1);
 const char *invalid[]={"", "<html>Busy</html>","<receptionReports>","<receptionReports><error code=\"429\"/></receptionReports>","<receptionReports><message>Busy</message></receptionReports>","<receptionReports>Rate limited</receptionReports>","<receptionReports><foo/></wrong>","<receptionReports/><receptionReports/>","<receptionReports><receptionReport></receptionReport></receptionReports>","<!DOCTYPE receptionReports><receptionReports/>","<receptionReports a=\"unterminated></receptionReports>"};
 for(unsigned i=0;i<sizeof(invalid)/sizeof(*invalid);i++){char copy[256];snprintf(copy,sizeof(copy),"%s",invalid[i]);memset(&s,0,sizeof(s));assert(parse_xml(copy,&s)==ESP_ERR_INVALID_RESPONSE&&!s.activity_complete&&!s.total_reports);}
 puts("PSK XML PASS: actual production parser accepts validated empty/current, comments cannot invent reports, whitespace records parse, invalid/truncated/HTML/provider-message bodies stay errors.");
}
'''
out=root/'build/spotting/psk-xml-test.c';out.write_text(pre+'\n'.join(fn(n) for n in ['attribute','mode_bit','band_index','parse_xml'])+body);binary=out.with_suffix('');subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-fsanitize=address,undefined','-I',str(root/'main'),'-I',str(root/'test/host'),str(out),str(root/'main/radio_spots_xml.c'),str(root/'main/radio_band_activity.c'),'-lm','-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
