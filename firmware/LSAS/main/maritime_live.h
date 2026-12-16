#pragma once
#include "lvgl.h"
#include "maritime_service.h"
/* UI-thread only. Updates pooled objects; never substitutes demo data. */
void maritime_live_create(lv_obj_t *parent, lv_obj_t *source_label, lv_obj_t *status_lamp);
void maritime_live_update(const maritime_result_t *result, int64_t now);
bool maritime_live_active(void);

lv_obj_t *maritime_live_header(lv_obj_t *parent,lv_event_cb_t menu,bool wifi_ready);
