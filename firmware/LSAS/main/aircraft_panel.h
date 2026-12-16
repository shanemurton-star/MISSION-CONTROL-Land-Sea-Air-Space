#pragma once
#include "lvgl.h"

typedef struct {
    lv_obj_t *source,*count,*nearest,*nearest_detail,*empty,*scope,*list;
} aircraft_panel_widgets_t;
typedef struct { lv_obj_t *button,*identity,*detail,*favorite,*classification,*glyph; } aircraft_panel_row_t;
/* Pure UI construction. No service access, settings, storage or station footer. */
void aircraft_panel_create(aircraft_panel_widgets_t *out,lv_event_cb_t menu,
                           lv_event_cb_t settings,lv_event_cb_t fleet);
void aircraft_panel_create_row(lv_obj_t *list,unsigned index,aircraft_panel_row_t *out);
void aircraft_panel_update_row(aircraft_panel_row_t *row,const char *identity,const char *classification,
    unsigned class_id,uint32_t color,float distance_nm,const char *altitude,float speed_knots,bool favorite);
/* Scope-relative geometry shared by decoration and actual target projection. */
void aircraft_panel_geometry(lv_obj_t *scope,int *cx,int *cy,int *radius);
bool aircraft_panel_project(lv_obj_t *scope,float distance_nm,float bearing,int *x,int *y);
/* Class silhouettes use the existing LIGHT/AIRLINER/MILITARY/OTHER order. */
lv_obj_t *aircraft_panel_glyph_create(lv_obj_t *parent);
void aircraft_panel_glyph_set(lv_obj_t *glyph,unsigned class_id,uint32_t color);
/* Bounded native fading sector; no bitmap canvas or transformed full plot. */
void radar_sweep_add(lv_obj_t *scope,int center_x,int center_y,int radius,
                     uint32_t color,uint32_t duration_ms);
