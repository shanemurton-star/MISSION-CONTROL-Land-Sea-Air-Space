#include "aircraft_geography.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void at(double lat, double lon, const char *expected) {
  char label[80];
  assert(aircraft_geography_label(lat, lon, label, sizeof(label)));
  if (strcmp(label, expected)) { fprintf(stderr,"%.3f %.3f: %s != %s\n",lat,lon,label,expected);assert(0); }
}
int main(void) {
 at(42.79,-83.63,"Michigan, US"); at(47.61,-122.33,"Washington, US");
 at(30.27,-97.74,"Texas, US"); at(61.22,-149.9,"Alaska, US");
 at(21.31,-157.86,"Hawaii, US"); at(43.65,-79.38,"Ontario, CA");
 at(49.28,-123.12,"British Columbia, CA"); at(45.5,-73.57,"Quebec, CA");
 at(51.51,-0.13,"United Kingdom"); at(48.86,2.35,"France");
 at(35.68,139.76,"Japan"); at(-33.87,151.21,"Australia");
 at(-23.55,-46.63,"Brazil"); at(19.43,-99.13,"Mexico");
 at(-17.77,178.07,"Fiji"); at(-85,0,"Antarctica"); at(-85,179,"Antarctica");
 // Lesotho is a polygon hole in South Africa; do not label it South Africa.
 at(-29.32,27.48,"Lesotho"); at(-33.92,18.42,"South Africa");
 char text[80]="old"; assert(!aircraft_geography_label(0,0,text,sizeof(text))&&!text[0]);
 assert(!aircraft_geography_label(NAN,0,text,sizeof(text)));
 assert(!aircraft_geography_label(91,0,text,sizeof(text)));
 assert(!aircraft_geography_label(0,181,text,sizeof(text)));
 char short_label[4];assert(aircraft_geography_label(42.79,-83.63,short_label,4)&&short_label[3]==0);
 assert(!aircraft_geography_label(0,0,NULL,0));
 // A full six-row refresh performs bounded, allocation-free lookups.
 for(unsigned i=0;i<10000;i++) at(42.79,-83.63,"Michigan, US");
 puts("Offline geography PASS: states/provinces, countries, islands/dateline, polar cap, enclaved country hole, ocean/invalid/unmapped, bounded label copies.");
}
