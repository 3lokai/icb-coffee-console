#include "audio.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define RATE 22050
#define RAMP 220 // 10 ms fade in/out: no clicks

typedef struct {
    uint16_t hz, ms; // hz 0 = silence
} tone_t;

// Calibration knob: the whole cue set. Kept short and in the 1.2-2.6 kHz band the small
// speaker reproduces well; warnings are lower, completion rises.
static const tone_t cues[CUE_COUNT][4] = {
    [CUE_TEST] = {{2000, 250}},
    [CUE_SCALE_BACK] = {{2000, 80}},
    [CUE_POUR] = {{2000, 110}, {0, 80}, {2000, 110}},
    [CUE_NEXT] = {{1500, 150}},
    [CUE_APPROACH] = {{2400, 60}},
    [CUE_STOP] = {{2600, 400}},
    [CUE_FLOW_HIGH] = {{1200, 90}, {0, 60}, {1200, 90}},
    [CUE_SCALE_LOST] = {{1500, 250}, {1200, 350}},
    [CUE_DONE] = {{1500, 120}, {2000, 120}, {2500, 250}},
};

static const char *TAG = "audio";
static QueueHandle_t queue;
static volatile int volume = 60; // ponytail: not persisted until Sprint 3 storage
static esp_codec_dev_handle_t speaker;
static int16_t *pcm; // RATE / 2 samples: longest tone 500 ms

static void play(cue_t cue)
{
    if (esp_codec_dev_set_out_vol(speaker, volume) != 0 || esp_codec_dev_set_out_mute(speaker, false) != 0) {
        ESP_LOGE(TAG, "Codec volume/unmute failed");
        return;
    }
    for (int n = 0; n < 4 && cues[cue][n].ms; ++n) {
        const tone_t *t = &cues[cue][n];
        int samples = RATE * t->ms / 1000;
        for (int i = 0; i < samples; ++i) {
            float env = i < RAMP ? (float)i / RAMP : samples - i < RAMP ? (float)(samples - i) / RAMP : 1;
            // -1 dBFS leaves headroom for the ramp.
            pcm[i] = t->hz ? (int16_t)(29000.0f * env * sinf(6.2831853f * t->hz * i / RATE)) : 0;
        }
        if (esp_codec_dev_write(speaker, pcm, samples * sizeof(*pcm)) != 0) ESP_LOGE(TAG, "Codec write failed");
    }
    vTaskDelay(pdMS_TO_TICKS(60)); // Drain the last DMA block before muting.
    esp_codec_dev_set_out_mute(speaker, true);
}

static void audio_task(void *arg)
{
    (void)arg;
    cue_t cue;
    while (xQueueReceive(queue, &cue, portMAX_DELAY)) {
        if (volume > 0) {
            play(cue);
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
}

esp_err_t audio_start(void)
{
    speaker = bsp_audio_codec_speaker_init();
    pcm = heap_caps_malloc(RATE / 2 * sizeof(*pcm), MALLOC_CAP_SPIRAM);
    if (speaker == NULL || pcm == NULL) {
        return ESP_FAIL;
    }
    esp_codec_dev_sample_info_t format = {.sample_rate = RATE, .channel = 1, .bits_per_sample = 16};
    if (esp_codec_dev_open(speaker, &format) != 0) {
        return ESP_FAIL;
    }
    esp_codec_dev_set_out_mute(speaker, true);
    queue = xQueueCreate(8, sizeof(cue_t));
    if (queue == NULL || xTaskCreate(audio_task, "audio", 4096, NULL, 4, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}

void audio_cue(cue_t cue)
{
    if (queue) xQueueSend(queue, &cue, 0);
}

void audio_set_volume(int v)
{
    volume = v < 0 ? 0 : v > 100 ? 100 : v;
}

int audio_volume(void)
{
    return volume;
}
