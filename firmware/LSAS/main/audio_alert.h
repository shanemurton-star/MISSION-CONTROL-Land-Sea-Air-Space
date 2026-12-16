#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t audio_alert_play_horn(void);
void audio_alert_set_volume(uint8_t volume);
