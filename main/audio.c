#include "audio.h"

#include <math.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#include "esp_timer.h"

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
static atomic_int ambient_sensitivity, ambient_level, ambient_status;
static atomic_bool playing;
static portMUX_TYPE event_lock = portMUX_INITIALIZER_UNLOCKED;
static int64_t last_sound_ms;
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
            atomic_store(&playing, true);
            play(cue);
            vTaskDelay(pdMS_TO_TICKS(250));
            atomic_store(&playing, false);
        }
    }
}

// Same mono/16-bit/22050 Hz format as speaker: the BSP shares the duplex I2S bus.
// Keep capture out of LVGL; never save or transmit samples.
static void ambient_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t mic = NULL;
    static int16_t samples[512];
    int floor = 0, streak = 0, warmup = 0, quiet = 0;
    bool armed = true;
    int64_t last = -10000;
    for (;;) {
        int sensitivity = atomic_load(&ambient_sensitivity);
        if (!sensitivity || atomic_load(&ambient_status) < 0) {
            streak = 0; floor = 0; warmup = 0; quiet = 0; armed = true;
            memset(samples, 0, sizeof(samples));
            atomic_store(&ambient_level, 0);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (!mic) {
            atomic_store(&ambient_status, 1);
            mic = bsp_audio_codec_microphone_init();
            esp_codec_dev_sample_info_t fmt = {.sample_rate=RATE,.channel=1,.bits_per_sample=16};
            if (!mic || esp_codec_dev_open(mic, &fmt) != 0) {
                atomic_store(&ambient_status, -1);
                ESP_LOGE(TAG, "Ambient microphone unavailable");
                continue;
            }
            atomic_store(&ambient_status, 2);
        }
        if (esp_codec_dev_read(mic, samples, sizeof(samples)) != 0) {
            atomic_store(&ambient_status, -1);
            ESP_LOGE(TAG, "Ambient microphone read failed");
            continue;
        }
        if (atomic_load(&playing) || !atomic_load(&ambient_sensitivity)) { streak = 0; continue; }
        int sum = 0;
        for (unsigned i=0; i<512; ++i) sum += samples[i];
        int mean = sum / 512, deviation = 0;
        for (unsigned i=0; i<512; ++i) {
            int d = samples[i] - mean;
            deviation += d < 0 ? -d : d;
        }
        int level = deviation / 512;
        atomic_store(&ambient_level, level);
        if (warmup < 40) { // roughly one second of calibration
            floor = warmup ? (floor * 7 + level) / 8 : level;
            ++warmup;
            continue;
        }
        const int margin[] = {0, 1000, 500, 220};
        const int multiplier[] = {0, 5, 3, 2};
        if (level > floor * multiplier[sensitivity] + margin[sensitivity]) {
            if (streak < 3) ++streak;
            quiet = 0;
        } else {
            streak = 0;
            if (quiet < 22) ++quiet;
            if (quiet >= 22) armed = true; // require about half a second of quiet to rearm
            floor = (floor * 31 + level) / 32;
        }
        int64_t now = esp_timer_get_time()/1000;
        if (armed && streak >= 3 && now - last >= 5000) {
            armed = false;
            portENTER_CRITICAL(&event_lock);
            last_sound_ms = now;
            portEXIT_CRITICAL(&event_lock);
            last = now;
            streak = 0;
        }
    }
}

void audio_ambient_set(int sensitivity)
{
    if (sensitivity < 0 || sensitivity > 3) return;
    if (!sensitivity) {
        portENTER_CRITICAL(&event_lock);
        last_sound_ms = 0;
        portEXIT_CRITICAL(&event_lock);
    }
    atomic_store(&ambient_sensitivity, sensitivity);
}
int audio_ambient_level(void) { return atomic_load(&ambient_level); }
int audio_ambient_status(void) { return atomic_load(&ambient_sensitivity) ? atomic_load(&ambient_status) : 0; }
int64_t audio_ambient_last_event_ms(void)
{
    portENTER_CRITICAL(&event_lock);
    int64_t value = last_sound_ms;
    portEXIT_CRITICAL(&event_lock);
    return value;
}

esp_err_t audio_start(void)
{
    speaker = bsp_audio_codec_speaker_init();
    pcm = heap_caps_malloc(RATE / 2 * sizeof(*pcm), MALLOC_CAP_SPIRAM);
    if (speaker == NULL || pcm == NULL) {
        atomic_store(&ambient_status, -1);
        return ESP_FAIL;
    }
    esp_codec_dev_sample_info_t format = {.sample_rate = RATE, .channel = 1, .bits_per_sample = 16};
    if (esp_codec_dev_open(speaker, &format) != 0) {
        atomic_store(&ambient_status, -1);
        return ESP_FAIL;
    }
    esp_codec_dev_set_out_mute(speaker, true);
    queue = xQueueCreate(8, sizeof(cue_t));
    if (queue == NULL || xTaskCreate(audio_task, "audio", 4096, NULL, 4, NULL) != pdPASS) {
        atomic_store(&ambient_status, -1);
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(ambient_task, "ambient", 4096, NULL, 3, NULL) != pdPASS) {
        atomic_store(&ambient_status, -1);
        ESP_LOGW(TAG, "Ambient task unavailable; speaker still usable");
    }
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
