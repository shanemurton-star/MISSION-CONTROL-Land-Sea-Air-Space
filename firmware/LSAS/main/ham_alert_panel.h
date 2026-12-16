#pragma once
#include "ham_alert_service.h"
#include "ui_theme.h"
void ham_alert_panel_open(void (*route)(ham_alert_kind_t, const char *));
void ham_alert_panel_settings(void);

/* Optional native Spotting route for immutable alert evidence and watch editor. */
void ham_alert_panel_set_spotting(void (*open)(uint32_t));
