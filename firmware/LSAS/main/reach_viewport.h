#pragma once
#include <math.h>
#include <stdbool.h>
/* Equirectangular endpoint convention shared by the image and report overlay.
 * Horizontal and vertical exploration are bounded: no duplicated seam dots. */
typedef struct {
  float x, y;
  unsigned zoom;
} reach_viewport_t;
static inline void reach_viewport_reset(reach_viewport_t *v) {
  *v = (reach_viewport_t){287.5f, 143.5f, 1};
}
static inline void reach_viewport_clamp(reach_viewport_t *v) {
  float hx = 287.5f / v->zoom, hy = 143.5f / v->zoom;
  v->x = fmaxf(hx, fminf(575 - hx, v->x));
  v->y = fmaxf(hy, fminf(287 - hy, v->y));
}
static inline void reach_viewport_inverse(const reach_viewport_t *v, float x,
                                          float y, float *lon, float *lat) {
  *lon = ((x - 287.5f) / v->zoom + v->x) / 575 * 360 - 180;
  *lat = 90 - ((y - 143.5f) / v->zoom + v->y) / 287 * 180;
}
static inline bool reach_viewport_project(const reach_viewport_t *v, float lat,
                                          float lon, int *x, int *y) {
  if (!isfinite(lat) || !isfinite(lon) || fabsf(lat) > 90 || fabsf(lon) > 180)
    return false;
  *x = lroundf((((lon + 180) / 360 * 575) - v->x) * v->zoom + 287.5f);
  *y = lroundf((((90 - lat) / 180 * 287) - v->y) * v->zoom + 143.5f);
  return true;
}
static inline void reach_viewport_zoom(reach_viewport_t *v, unsigned z,
                                       float ax, float ay) {
  if (z < 1)
    z = 1;
  if (z > 4)
    z = 4;
  v->x += (ax - 287.5f) * (1.0f / v->zoom - 1.0f / z);
  v->y += (ay - 143.5f) * (1.0f / v->zoom - 1.0f / z);
  v->zoom = z;
  reach_viewport_clamp(v);
}
static inline void reach_viewport_pan(reach_viewport_t *v, int dx, int dy) {
  v->x -= dx / (float)v->zoom;
  v->y -= dy / (float)v->zoom;
  reach_viewport_clamp(v);
}

/* Native canvas adapter. Saved exploration stays in the canonical 575×287
 * endpoint world; all rendering and pointer transforms use this geometry. */
typedef struct {float scale,cx,cy;int width,height;} reach_canvas_t;
static inline reach_canvas_t reach_canvas(int w,int h){
 return (reach_canvas_t){fminf((w-1)/575.f,(h-1)/287.f),(w-1)/2.f,(h-1)/2.f,w,h};
}
static inline bool reach_viewport_project_canvas(const reach_viewport_t *v,reach_canvas_t c,float lat,float lon,int *x,int *y){
 if(!isfinite(lat)||!isfinite(lon)||fabsf(lat)>90||fabsf(lon)>180)return false;
 *x=lroundf((((lon+180)/360*575)-v->x)*v->zoom*c.scale+c.cx);
 *y=lroundf((((90-lat)/180*287)-v->y)*v->zoom*c.scale+c.cy);return true;
}
static inline void reach_viewport_inverse_canvas(const reach_viewport_t *v,reach_canvas_t c,float x,float y,float *lon,float *lat){
 *lon=((x-c.cx)/(v->zoom*c.scale)+v->x)/575*360-180;
 *lat=90-((y-c.cy)/(v->zoom*c.scale)+v->y)/287*180;
}
static inline void reach_viewport_zoom_canvas(reach_viewport_t *v,reach_canvas_t c,unsigned z,float x,float y){
 reach_viewport_zoom(v,z,(x-c.cx)/c.scale+287.5f,(y-c.cy)/c.scale+143.5f);
}
static inline void reach_viewport_pan_canvas(reach_viewport_t *v,reach_canvas_t c,int dx,int dy){
 v->x-=dx/(v->zoom*c.scale);v->y-=dy/(v->zoom*c.scale);reach_viewport_clamp(v);
}
