#pragma once
#include "maritime_service.h"
#include "ui_theme.h"
/* Immutable copied fields; no service pointers, no follow-up network request.
 */
lv_obj_t *maritime_profile_open(const maritime_vessel_t *v, int64_t now);
const char *maritime_navigation_name(uint8_t status);
