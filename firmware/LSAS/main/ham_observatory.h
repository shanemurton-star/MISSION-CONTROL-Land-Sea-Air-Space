#pragma once
#include "lvgl.h"
#include "ham_contact.h"

/* Presentation only. Services, identity validation and refresh policy stay in main. */
typedef struct {
    lv_obj_t *source, *metrics[11], *values[11], *live, *footer_note, *name, *role;
} pota_observatory_t;
void pota_observatory_create(pota_observatory_t *v, const char *call, const char *name,
    const char *role, const char *const values[11], lv_event_cb_t metric,
    lv_event_cb_t menu, lv_event_cb_t settings, lv_event_cb_t live);
lv_obj_t *pota_observatory_unconfigured(lv_event_cb_t menu,lv_event_cb_t settings,
    lv_event_cb_t live,lv_event_cb_t station);
typedef struct {
    lv_obj_t *source, *summary, *total, *modes[8], *mode_counts[8], *bars[11], *counts[11], *farthest[11];
} band_observatory_t;
void band_observatory_create(band_observatory_t *v, unsigned mask, lv_event_cb_t mode,
    lv_event_cb_t menu, lv_event_cb_t settings);
typedef struct {
    lv_obj_t *source,*call,*name,*country,*city,*flag,*photo,*activity,*dot,*radio[4],*footer;
    lv_obj_t *profile,*provenance,*logged,*confirmed_total,*listener,*history_action,*wifi,*lookup_ready,*frequency_caption;
    lv_obj_t *history,*scroll,*message,*rows[HAM_CONTACT_RECENT_MAX];
    lv_obj_t *dates[HAM_CONTACT_RECENT_MAX],*details[HAM_CONTACT_RECENT_MAX],*confirmed[HAM_CONTACT_RECENT_MAX];
} contact_observatory_t;
void contact_observatory_create(contact_observatory_t *v, lv_event_cb_t menu,
    lv_event_cb_t settings, lv_event_cb_t configure, lv_event_cb_t history);
uint32_t contact_observatory_image_scale(unsigned width, unsigned height,
    unsigned area_width, unsigned area_height);
void contact_observatory_callsign(lv_obj_t *label,const char *callsign);

typedef struct {
    lv_obj_t *source,*station,*condition,*refresh,*local,*utc,*date;
    lv_obj_t *metric_units[6],*metrics[6],*metric_tiles[6],*scale_values[3],*scale_details[3],*scale_tiles[3];
    lv_obj_t *day[10],*night[10],*rails[3][6],*rail_labels[3][6];
} solar_observatory_t;
void solar_observatory_create(solar_observatory_t *v,const char *station,
    lv_event_cb_t menu,lv_event_cb_t settings,lv_event_cb_t explain);
void solar_observatory_scale(solar_observatory_t *v,unsigned scale,unsigned category,uint32_t color);
void solar_observatory_fit(solar_observatory_t *v);
typedef struct {
    lv_obj_t *source,*plot,*layer,*loading,*attribution,*list,*stats[3],*empty;
    lv_obj_t *rows[5],*names[5],*distances[5],*modes[5],*frequencies[5],*dots[5];
    lv_obj_t *zoom_minus,*zoom_plus,*zoom_label;
} parks_observatory_t;
void parks_observatory_create(parks_observatory_t *v,lv_event_cb_t menu,lv_event_cb_t settings,
    lv_event_cb_t profile,lv_event_cb_t dossier);
void parks_observatory_row(parks_observatory_t *v,unsigned i,const char *name,
    const char *distance,const char *mode,const char *frequency,uint32_t color);
void parks_observatory_counts(parks_observatory_t *v,const unsigned values[3]);
typedef struct {
    lv_obj_t *source,*metrics[5],*metric_tiles[5],*regions[7],*region_counts[7],*percent[7];
    lv_obj_t *band_message,*mode_message,*recent_message,*middle,*right;
    lv_obj_t *bucket_rows[2][8],*bucket_names[2][8],*bucket_counts[2][8],*bars[2][8];
    lv_obj_t *recent_rows[6],*recent_fields[6][4];
} logbook_observatory_t;
void logbook_observatory_create(logbook_observatory_t *v,lv_event_cb_t menu,lv_event_cb_t settings,
    lv_event_cb_t qrz,lv_event_cb_t search,lv_event_cb_t metric,lv_event_cb_t continent);
void logbook_observatory_update(logbook_observatory_t *v,const logbook_stats_t *stats);
