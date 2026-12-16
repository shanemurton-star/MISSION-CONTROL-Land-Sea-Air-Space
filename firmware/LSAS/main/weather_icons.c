#include <ctype.h>
#include <string.h>
#include "weather_icons.h"
#include "weather_locked_art.h"
static bool has(const char *s, const char *term) {
  if (!s) return false;
  for (; *s; s++) {
    const char *a=s,*b=term;
    while (*a && *b && tolower((unsigned char)*a)==tolower((unsigned char)*b)) {a++;b++;}
    if (!*b) return true;
  }
  return false;
}
static bool code(const char *uri,const char *token) {
  if (!uri) return false;
  size_t n=strlen(token);
  for(const char *p=uri;(p=strchr(p,'/'));p++)
    if(!strncmp(p+1,token,n) && (p[n+1]==0||p[n+1]==','||p[n+1]=='/'||p[n+1]=='?'))return true;
  return false;
}
const lv_image_dsc_t *weather_condition_asset(const char *s,const char *uri) {
  bool night=has(uri,"/night/")||has(s,"tonight");
  if(code(uri,"tornado")||code(uri,"hurricane")||code(uri,"tropical_storm")||code(uri,"tsra")||code(uri,"tsra_sct")||code(uri,"tsra_hi")||has(s,"thunder")||has(s,"storm"))return &wx_art_storm;
  if(code(uri,"blizzard")||code(uri,"snow")||code(uri,"sleet")||code(uri,"fzra")||code(uri,"rain_snow")||code(uri,"rain_sleet")||code(uri,"snow_sleet")||code(uri,"rain_fzra")||code(uri,"snow_fzra")||has(s,"snow")||has(s,"sleet")||has(s,"ice")||has(s,"freezing"))return &wx_art_snow;
  if(code(uri,"rain")||code(uri,"rain_showers")||code(uri,"rain_showers_hi")||has(s,"rain")||has(s,"shower")||has(s,"drizzle"))return &wx_art_rain;
  if(code(uri,"fog")||code(uri,"haze")||code(uri,"smoke")||code(uri,"dust")||has(s,"fog")||has(s,"mist")||has(s,"haze")||has(s,"smoke")||has(s,"dust"))return &wx_art_fog;
  if(code(uri,"few")||code(uri,"sct")||code(uri,"wind_few")||code(uri,"wind_sct")||has(s,"partly")||has(s,"mostly sunny")||has(s,"mostly clear")||has(s,"few clouds"))return night?&wx_art_partly_night:&wx_art_partly;
  if(code(uri,"bkn")||code(uri,"ovc")||code(uri,"wind_bkn")||code(uri,"wind_ovc")||has(s,"cloud")||has(s,"overcast"))return &wx_art_cloud;
  if(code(uri,"skc")||code(uri,"wind_skc")||code(uri,"hot")||code(uri,"cold")||has(s,"sun")||has(s,"clear")||has(s,"fair"))return night?&wx_art_clear_night:&wx_art_sun;
  if(has(s,"wind")||has(s,"breezy"))return &wx_art_wind;
  if(!s||!s[0]||has(s,"unavailable")||has(s,"not reported"))return &wx_art_unreported;
  return &wx_art_unknown;
}
/* The approved hourly page retains its original 64px artwork. Provider
 * classification is still shared; current Weather and Mission Control both
 * use the full-size editorial assets above. No hourly layout/art redesign. */
#include "assets/dashboard/DashboardIconAssets.inc"
#define HOURLY_ART(name, bytes) static const lv_image_dsc_t name = { \
 .header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=64,.h=64}, \
 .data_size=sizeof(bytes),.data=bytes }
HOURLY_ART(hour_partly,assets_icons_weather_partly_png);
HOURLY_ART(hour_sun,assets_icons_weather_sunny_png);
HOURLY_ART(hour_cloud,assets_icons_weather_cloudy_png);
HOURLY_ART(hour_rain,assets_icons_weather_rain_png);
HOURLY_ART(hour_storm,assets_icons_weather_storm_png);
HOURLY_ART(hour_snow,assets_icons_weather_snow_png);
HOURLY_ART(hour_fog,assets_icons_weather_fog_png);
static const lv_image_dsc_t *hourly_asset(const char *s) {
 const lv_image_dsc_t *art=weather_condition_asset(s,NULL);
 if(art==&wx_art_sun)return &hour_sun;
 if(art==&wx_art_cloud)return &hour_cloud;
 if(art==&wx_art_partly)return &hour_partly;
 if(art==&wx_art_rain)return &hour_rain;
 if(art==&wx_art_storm)return &hour_storm;
 if(art==&wx_art_snow)return &hour_snow;
 if(art==&wx_art_fog)return &hour_fog;
 return art;
}
lv_obj_t *weather_icon_create(lv_obj_t *p,const char *s) {
  lv_obj_t *image=lv_image_create(p);lv_image_set_src(image,hourly_asset(s));
  lv_obj_set_size(image,64,64);lv_image_set_inner_align(image,LV_IMAGE_ALIGN_CONTAIN);return image;
}
void weather_icon_set_condition(lv_obj_t *image,const char *s) {
  if(image)lv_image_set_src(image,hourly_asset(s));
}
