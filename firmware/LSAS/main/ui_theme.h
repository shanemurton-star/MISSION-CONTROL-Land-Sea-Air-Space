#pragma once
#include "lvgl.h"
#include "ui_palette.h"
/* Canonical application palette. Override only for host variant verification. */
#ifndef UI_ACCENT_BLUE
#define UI_ACCENT_BLUE UI_EDITORIAL_POSITIVE
#endif
#ifndef UI_PANEL_BORDER_PX
#define UI_PANEL_BORDER_PX 0
#endif
#if UI_PANEL_BORDER_PX < 0 || UI_PANEL_BORDER_PX > 2
#error "UI_PANEL_BORDER_PX must be 0..2"
#endif
#define UI_PANEL_BORDER_COLOR UI_ACCENT_BLUE
#define UI_PAGE_SURFACE UI_EDITORIAL_BACKGROUND
#define UI_PANEL_SURFACE UI_EDITORIAL_BACKGROUND
#define UI_INNER_SURFACE 0x192A34
#define UI_CONTROL_SURFACE UI_EDITORIAL_CONTROL
#define UI_SELECTED_SURFACE 0x314D56
#define UI_PRESSED_SURFACE 0x355962
#define UI_TEXT UI_EDITORIAL_PRIMARY
#define UI_MUTED UI_EDITORIAL_SECONDARY
#define UI_ICON UI_EDITORIAL_PRIMARY
#define UI_MINT UI_EDITORIAL_POSITIVE
#define UI_AMBER UI_EDITORIAL_WARM
#define UI_PANEL_RADIUS 16
/* Geometry is effective content inset (border + padding), not raw padding. */
void ui_theme_panel(lv_obj_t *o,int inset);
void ui_theme_control(lv_obj_t *o,int inset);
void ui_theme_surface(lv_obj_t *o,uint32_t color,int inset);
void ui_theme_graphic(lv_obj_t *o);
void ui_theme_page(lv_obj_t *screen);
void ui_theme_install(lv_display_t *display);
bool ui_theme_is_panel(lv_obj_t *o);
/* Structural separators are deliberately suppressed; chart/map strokes do not
 * use this helper. Fixed bounds remain so existing relative alignment is stable. */
void ui_theme_separator(lv_obj_t *o);
/* Creation-time adapters for explicitly audited legacy constructors. */
void ui_theme_adopt_panel(lv_obj_t *o);
void ui_theme_adopt_control(lv_obj_t *o);

typedef enum {UI_TYPE_PAGE,UI_TYPE_SECTION,UI_TYPE_HERO,UI_TYPE_METRIC,UI_TYPE_BODY,UI_TYPE_CAPTION,UI_TYPE_TABLE,UI_TYPE_SMALL} ui_type_role_t;
const lv_font_t *ui_type_font(ui_type_role_t role);
lv_obj_t *ui_text(lv_obj_t *parent,const char *text,ui_type_role_t role,uint32_t color,int x,int y,int w,int h);
lv_obj_t *ui_centered_value(lv_obj_t *parent,int x,int y,int w,int h,ui_type_role_t role,uint32_t color);
void ui_text_fit(lv_obj_t *label,ui_type_role_t role);

/* A metric owns one common horizontal axis for caption, value, unit and note.
 * Separate hit targets (e.g. info buttons) belong to the caller, not the axis. */
typedef struct { lv_obj_t *root,*caption,*value,*unit,*note; } ui_metric_t;
ui_metric_t ui_metric_create(lv_obj_t *parent,int x,int y,int w,int h,
    const char *caption,const char *value,const char *unit,const char *note,uint32_t color);
