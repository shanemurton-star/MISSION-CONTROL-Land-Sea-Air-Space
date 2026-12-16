#pragma once
#include "lvgl.h"
#include "pota_history.h"
void pota_history_open(const char *station, unsigned metric,
                       lv_event_cb_t settings);
/* Presentation entry for native regression/render fixtures; same runtime tree.
 */
void pota_history_panel_show(const ph_query_t *query, const ph_view_t *view,
                             lv_event_cb_t settings);

bool pota_history_panel_active(void);
