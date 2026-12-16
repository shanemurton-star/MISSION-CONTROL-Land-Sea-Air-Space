#pragma once
#include "lvgl.h"
/* Creates bounded, simulated content inside the shared 968 x 544 page area.
 * No service writes, timers or retained screen pointers. */
void maritime_command_create(lv_obj_t *parent);
