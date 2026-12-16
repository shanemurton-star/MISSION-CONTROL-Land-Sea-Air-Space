#pragma once
#include "editorial_widgets.h"
#include "aprs_types.h"
enum { APRS_DASHBOARD_ROWS=16 };
typedef struct {lv_obj_t *box,*icon,*name,*type,*distance,*heard,*favorite;} aprs_dashboard_row_t;
typedef struct {
 lv_obj_t *source,*lamp,*tracked,*packets,*breakdown,*list,*empty,*plot,*content,*layer,*home_label,*receipt,*map_status,*coverage;
 lv_obj_t *tabs[6],*zoom[3];aprs_dashboard_row_t rows[APRS_DASHBOARD_ROWS];
} aprs_dashboard_t;
void aprs_dashboard_create(aprs_dashboard_t *,int,lv_event_cb_t,lv_event_cb_t,lv_event_cb_t,lv_event_cb_t,lv_event_cb_t);
void aprs_dashboard_source(aprs_dashboard_t *,const char *,uint32_t);
void aprs_dashboard_row(aprs_dashboard_t *,unsigned,const aprs_station_t *,bool,int64_t);
lv_obj_t *aprs_symbol_create(lv_obj_t *,int,int,int);
void aprs_symbol_set(lv_obj_t *,aprs_station_type_t,uint32_t);
uint32_t aprs_symbol_color(aprs_station_type_t);

void aprs_dashboard_counts(aprs_dashboard_t *,uint32_t,uint32_t);
