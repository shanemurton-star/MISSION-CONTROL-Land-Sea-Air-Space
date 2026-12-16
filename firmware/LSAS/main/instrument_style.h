#pragma once
#include "ui_theme.h"
/* Compatibility aliases: there is only one canonical frame/color setting. */
#define INSTRUMENT_PANEL_BORDER_PX UI_PANEL_BORDER_PX
#define INSTRUMENT_PANEL_INSET_COMPENSATION (2 - UI_PANEL_BORDER_PX)
#define HAM_PANEL_BORDER_COLOR UI_PANEL_BORDER_COLOR
static inline void instrument_panel_style(lv_obj_t *panel,uint32_t accent,int inset)
{
 (void)accent;ui_theme_panel(panel,inset);lv_obj_clear_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
}
