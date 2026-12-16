#pragma once
#include "lvgl.h"
#include "aircraft_service.h"
#include "satellite_service.h"
#include "satellite_radio.h"
typedef struct {
 lv_obj_t *root,*card,*favorite,*track,*close,*airline,*route,*cities,*details;
 lv_obj_t *values[4];
} aircraft_dossier_t;
void aircraft_dossier_create(aircraft_dossier_t *v,const aircraft_target_t *t,const char *identity,const char *motion,
 lv_event_cb_t close,lv_event_cb_t favorite,lv_event_cb_t track,size_t index);
void aircraft_dossier_route(aircraft_dossier_t *v,const char *airline,const char *route,const char *cities);
typedef struct {
 lv_obj_t *root,*card,*close,*status,*age,*dot,*pointing[3],*range_unit,*pass[4],*radio_scroll;
} satellite_dossier_t;
void satellite_dossier_create(satellite_dossier_t *v,const satellite_record_t *sat,const satellite_radio_profile_t *profile,lv_event_cb_t close);
void satellite_dossier_update(satellite_dossier_t *v,const satellite_record_t *sat,bool available,bool active,int64_t age,const char *aos,const char *peak,const char *los);
