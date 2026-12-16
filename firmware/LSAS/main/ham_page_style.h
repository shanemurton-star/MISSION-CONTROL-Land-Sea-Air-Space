#pragma once
#include "lvgl.h"

/* Creation-time only: preserves control geometry, state colors and map assets. */
void ham_page_style_apply(lv_obj_t *root, uint32_t accent);
