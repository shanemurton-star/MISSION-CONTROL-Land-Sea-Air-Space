"""Ensure Spotting uses the callbook side channel without replacing WSJT-X state."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2];s=(root/'main/main.c').read_text();m=re.search(r'static bool contact_context_copy\([^;{}]*\)\s*\{',s);i=s.index('{',m.start())+1;depth=1
while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
prefix=r'''
#include "spotting_model.h"
#include "wsjtx_service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
static bool spotting_contact_active,profile_available;
static esp_err_t spotting_contact_error;
static sp_report_t spotting_contact_report;
static wsjtx_result_t radio,profile;
bool wsjtx_service_copy_latest(wsjtx_result_t *r){*r=radio;return true;}
bool wsjtx_service_copy_requested_profile(wsjtx_result_t *r){if(profile_available)*r=profile;return profile_available;}
'''
body=r'''
int main(void){radio=(wsjtx_result_t){.callsign="N7JFB",.dial_frequency_hz=7074000,.transmitting=true};wsjtx_result_t copy,before=radio;assert(contact_context_copy(&copy)&&!strcmp(copy.callsign,"N7JFB")&&copy.transmitting);spotting_contact_active=true;spotting_contact_report=(sp_report_t){.call="K8ABC",.hz=14210000,.mode=SP_SSB};assert(contact_context_copy(&copy)&&!strcmp(copy.callsign,"K8ABC")&&copy.dial_frequency_hz==14210000&&!strcmp(copy.mode,"SSB")&&!copy.transmitting&&!copy.decoding&&copy.distance_miles==-1);profile_available=true;profile=(wsjtx_result_t){.callsign="W1WRONG",.callbook_valid=true};assert(contact_context_copy(&copy)&&!copy.callbook_valid&&!strcmp(copy.callsign,"K8ABC"));profile=(wsjtx_result_t){.callsign="K8ABC",.callbook_valid=true,.callbook_name="Example operator",.dial_frequency_hz=1};assert(contact_context_copy(&copy)&&copy.callbook_valid&&copy.dial_frequency_hz==14210000);assert(!memcmp(&radio,&before,sizeof(radio)));spotting_contact_active=false;assert(contact_context_copy(&copy)&&!strcmp(copy.callsign,"N7JFB")&&copy.transmitting);puts("Spotting contact context PASS: independent callbook profile, pending/wrong-call guard, original spot frequency/mode and untouched WSJT-X radio state.");}
'''
out=root/'build/spotting/context-test.c';out.write_text(prefix+s[m.start():i]+body);binary=out.with_suffix('');subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(root/'main'),'-I',str(root/'test/host'),str(out),str(root/'main/spotting_model.c'),'-lm','-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
