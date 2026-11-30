#pragma once
#include "brew.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define BREW_RECENT_MAX 12
#define BREW_ID_LEN 33
#define BREW_NOTES_LEN 160

typedef struct {
    char id[BREW_ID_LEN];
    int64_t completed_at; // Unix seconds; 0 if clock not set
    char brewer[RECIPE_NAME_LEN], recipe[RECIPE_NAME_LEN];
    float dose, water;
    bool water_valid;
    uint32_t duration_ms;
    uint8_t ratings[4]; // overall, sweetness, acidity, body; 0 = not rated
} brew_record_summary_t;

typedef enum { RECORD_IDLE, RECORD_SAVING, RECORD_SAVED, RECORD_FAILED } record_status_t;
// Call once after SD mount. The worker owns file IO.
void brew_records_start(void);
void brew_record_id(char out[BREW_ID_LEN]);
// Source brew and recipe must remain immutable until status is no longer SAVING.
bool brew_records_save(const brew_t *brew, const char *id, int64_t completed_at,
                       const uint8_t ratings[4], const char *notes);
record_status_t brew_records_status(void);
int brew_records_recent(brew_record_summary_t *out, int capacity);
