#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

// Short tone cues, played one after another by a background task so callers never block.
typedef enum {
    CUE_TEST,      // diagnostics beep
    CUE_SCALE_BACK,
    CUE_POUR,      // start pouring
    CUE_NEXT,      // next non-pour stage
    CUE_APPROACH,
    CUE_STOP,      // target reached
    CUE_FLOW_HIGH,
    CUE_SCALE_LOST,
    CUE_DONE,
    CUE_COUNT,
} cue_t;

esp_err_t audio_start(void);
void audio_cue(cue_t cue);       // Drops the cue if the queue is full.
void audio_set_volume(int volume); // 0-100; 0 silences cues.
int audio_volume(void);

