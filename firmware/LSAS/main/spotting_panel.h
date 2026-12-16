#pragma once
#include "lvgl.h"
#include "spotting_service.h"
void spotting_panel_create(lv_event_cb_t menu, lv_event_cb_t settings,
                           lv_event_cb_t alerts,
                           void (*contact)(const sp_report_t *),
                           void (*logbook)(const sp_report_t *));
void spotting_panel_focus(const sp_report_t *report);
/* Shared Ham Alerts toast; blocked during drawers, screen-off and keyboard
 * edits. */
void spotting_notice_tick(bool blocked, void (*open)(uint32_t));
