#pragma once
#include "lvgl.h"
#include "pota_dx.h"
void pota_dx_open(const char *station, ph_role_t role, lv_event_cb_t settings);
/* The same native widget tree, with explicit fixtures for rendering/tests. */
void pota_dx_panel_show(const pd_query_t *query, const pd_view_t *view,
                        lv_event_cb_t settings);
