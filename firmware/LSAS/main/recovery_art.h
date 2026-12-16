#pragma once
#include "lvgl.h"
/* Immutable, bounded, page-owned SD illustrations; no GUI-thread file reads. */
lv_obj_t *recovery_art_place(lv_obj_t *parent,const char *key,int x,int y,int w,int h);
#ifndef ESP_PLATFORM
void recovery_art_host_root(const char *directory);
#endif

uint32_t recovery_art_live_bytes(void);
