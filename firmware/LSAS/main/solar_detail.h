#pragma once
#include "lvgl.h"
#include "solar_history.h"
void solar_detail_open(unsigned metric, const solar_snapshot_t *, lv_event_cb_t menu,
                       lv_event_cb_t settings);
void solar_detail_show(unsigned metric, const solar_snapshot_t *, const sh_view_t *,
                       lv_event_cb_t menu, lv_event_cb_t settings);

void solar_detail_update(const sh_view_t *);
