#pragma once
#include "FreeRTOS.h"
int xTaskCreate(void (*)(void *), const char *, unsigned, void *, unsigned, void *);
void vTaskDelay(unsigned);

int xTaskCreateWithCaps(void (*)(void *), const char *, unsigned, void *, unsigned, void *, unsigned);
unsigned uxTaskGetStackHighWaterMark(void *);
