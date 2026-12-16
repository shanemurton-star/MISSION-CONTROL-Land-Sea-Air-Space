#pragma once
#include "task.h"
static inline int xTaskCreateWithCaps(void (*fn)(void*),const char*n,unsigned s,void*a,unsigned p,void*h,unsigned caps){(void)caps;return xTaskCreate(fn,n,s,a,p,h);}
static inline void vTaskDeleteWithCaps(void*p){vTaskDelete(p);}
