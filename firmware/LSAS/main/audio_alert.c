#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "audio_alert.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_7b.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SAMPLE_RATE 22050
#define CHUNK_SAMPLES 512

static const char *TAG = "audio_alert";
static bool playing;
static esp_codec_dev_handle_t speaker;
static uint8_t speaker_volume = 80;

static void horn_task(void *argument)
{
    (void)argument;
    ESP_LOGI(TAG, "Starting speaker diagnostic on ES8311 / GPIO %d PA", BSP_POWER_AMP_IO);
    if (!speaker) speaker = bsp_audio_codec_speaker_init();
    esp_codec_dev_sample_info_t format = {
        .sample_rate = SAMPLE_RATE,
        .channel = 1,
        .bits_per_sample = 16,
    };
    if (!speaker) {
        ESP_LOGE(TAG, "BSP did not create an ES8311 speaker handle");
        playing = false;
        vTaskDelete(NULL);
        return;
    }
    int result = esp_codec_dev_open(speaker, &format);
    if (result != 0) {
        ESP_LOGE(TAG, "Could not open speaker codec: %d", result);
        playing = false;
        vTaskDelete(NULL);
        return;
    }
    result = esp_codec_dev_set_out_vol(speaker, speaker_volume);
    ESP_LOGI(TAG, "Set speaker volume to %u: result=%d", speaker_volume, result);
    result = esp_codec_dev_set_out_mute(speaker, false);
    ESP_LOGI(TAG, "Unmuted speaker: result=%d", result);
    int16_t *samples = malloc(CHUNK_SAMPLES * sizeof(*samples));
    if (!samples) ESP_LOGE(TAG, "Could not allocate audio sample buffer");
    const int total = SAMPLE_RATE * 5 / 2;
    size_t bytes_written = 0;
    for (int offset = 0; samples && offset < total; offset += CHUNK_SAMPLES) {
        int count = total - offset < CHUNK_SAMPLES ? total - offset : CHUNK_SAMPLES;
        for (int i = 0; i < count; ++i) {
            int sample_index = offset + i;
            float t = (float)sample_index / SAMPLE_RATE;
            float envelope = fminf(1.0f, t * 8.0f) * fminf(1.0f, (2.5f - t) * 4.0f);
            /* Harmonics retain the character of a freighter horn while staying
             * in the useful range of the panel's compact speaker. */
            float wave = sinf(2.0f * (float)M_PI * 196.0f * t) * 0.45f +
                sinf(2.0f * (float)M_PI * 294.0f * t) * 0.35f +
                sinf(2.0f * (float)M_PI * 392.0f * t) * 0.20f;
            samples[i] = (int16_t)(wave * envelope * 22000.0f);
        }
        result = esp_codec_dev_write(speaker, samples, count * sizeof(*samples));
        if (result != 0) {
            ESP_LOGE(TAG, "Audio write failed after %u bytes: %d", (unsigned)bytes_written, result);
            break;
        }
        bytes_written += count * sizeof(*samples);
    }
    free(samples);
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_LOGI(TAG, "Speaker diagnostic complete: %u PCM bytes written", (unsigned)bytes_written);
    esp_codec_dev_close(speaker);
    playing = false;
    vTaskDelete(NULL);
}

void audio_alert_set_volume(uint8_t volume)
{
    speaker_volume = volume > 100 ? 100 : volume;
}

esp_err_t audio_alert_play_horn(void)
{
    if (playing) return ESP_ERR_INVALID_STATE;
    playing = true;
    if (xTaskCreate(horn_task, "ship_horn", 6144, NULL, 4, NULL) != pdPASS) {
        playing = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
