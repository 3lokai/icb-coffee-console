#pragma once
#include <stdbool.h>
#include <stdint.h>

// Brew engine: recipes as data, one validator, one state machine.
// Pure C so it builds on the host: test/brew_test.c. Schema: docs/brew-engine.md.

#define RECIPE_MAX_STAGES 16
#define RECIPE_NAME_LEN 32     // includes NUL
#define RECIPE_TEXT_LEN 64     // instructions, includes NUL
#define RECIPE_PREP_LEN 128    // prepare text, includes NUL
#define RECIPE_MAX_S 1800      // any duration or start time, seconds

#define BREW_APPROACH_G 10.0f  // calibration knob: "approaching target" this far before it
#define BREW_POUR_START_G 3.0f // calibration knob: water rise that counts as pouring
#define BREW_FLOW_HIGH 1.3f    // calibration knob: flow above target × this warns
#define BREW_LOG_MS 200        // log sample interval at the start of a brew
#define BREW_LOG_CAP 4096      // 13.6 min at 200 ms; then decimates (see brew.c)

typedef enum { STAGE_BLOOM, STAGE_POUR, STAGE_WAIT, STAGE_DRAWDOWN, STAGE_ACTION, STAGE_TYPE_COUNT } stage_type_t;
typedef enum { START_AFTER_PREVIOUS, START_AT_TIME, START_MANUAL, START_COUNT } start_t;

typedef struct {
    stage_type_t type;
    start_t start;
    uint16_t start_at_s;  // START_AT_TIME: brew elapsed seconds
    float target_weight;  // BLOOM/POUR: cumulative water in g since brew start
    uint16_t duration_s;  // WAIT: stage length; others: guidance only; 0 = none
    float target_flow;    // BLOOM/POUR: g/s guidance; 0 = none
    char instructions[RECIPE_TEXT_LEN];
} stage_t;

typedef struct {
    char name[RECIPE_NAME_LEN];
    char brewer[RECIPE_NAME_LEN];
    float dose;           // g coffee
    float target_water;   // g, must equal the last pour target
    float temperature;    // °C
    char grind[RECIPE_NAME_LEN];
    char prepare[RECIPE_PREP_LEN]; // optional: done before the dose step (rinse, ice in the carafe)
    uint8_t stage_count;
    stage_t stages[RECIPE_MAX_STAGES];
} recipe_t;

// NULL if valid, else a short reason. Every recipe goes through this: bundled, saved, generated.
const char *recipe_validate(const recipe_t *r);

// Scale a copy from the original recipe; timing and flow guidance stay unchanged.
const char *recipe_adjust(recipe_t *out, const recipe_t *base, float dose, float water, float temperature);

extern const recipe_t bundled_recipes[];
extern const int bundled_recipe_count;

typedef enum {
    EV_STAGE_START,    // next stage (a POUR/BLOOM start = "start pouring" cue)
    EV_APPROACHING,    // within BREW_APPROACH_G of the pour target
    EV_TARGET_REACHED, // pour target reached: stop pouring
    EV_FLOW_HIGH,      // flow above target × BREW_FLOW_HIGH; re-arms once flow drops below target
    EV_SCALE_LOST,     // readings stale: weight progression and flow guidance paused
    EV_SCALE_BACK,
    EV_COMPLETE,
    EV_CANCELLED,
} brew_event_t;

typedef enum { BREW_IDLE, BREW_DOSE, BREW_RUNNING, BREW_DONE, BREW_CANCELLED } brew_phase_t;

typedef struct {
    float grams;    // scale reading (scale's own zero)
    float flow_gps;
    bool stable;
    bool live;      // false = stale or disconnected; the values above are ignored
} brew_reading_t;

typedef struct brew brew_t;
typedef void (*brew_event_cb)(brew_t *b, brew_event_t ev, void *ctx);

typedef struct {
    uint32_t t_ms[BREW_LOG_CAP]; // since brew start
    float water_g[BREW_LOG_CAP];
    float flow_gps[BREW_LOG_CAP];
    int count;
    uint32_t interval_ms;
    uint32_t stage_start_ms[RECIPE_MAX_STAGES], stage_end_ms[RECIPE_MAX_STAGES];
} brew_log_t;

struct brew {
    const recipe_t *r;
    brew_phase_t phase;
    int stage;            // current stage index
    bool stage_active;    // false while waiting on its start condition
    int64_t now_ms, brew_start_ms, stage_start_ms; // monotonic clock only
    float tare_g;         // reading at brew start; water = reading - tare
    float stage_start_water;
    float water_g, flow_gps;
    float dose;           // g coffee actually used; the user enters it, default from the recipe
    bool live, approaching, flow_high;
    bool tare_valid, water_valid; // measured water only; never infer from manual confirmation
    bool manual_start; // no baseline; reconnect cannot safely reconstruct cumulative water
    brew_event_cb cb;
    void *ctx;
    brew_log_t log;
};

// Validates, then waits for the dose and Continue. Returns the validation error, or NULL.
const char *brew_begin(brew_t *b, const recipe_t *r, brew_event_cb cb, void *ctx);
// Feed every reading (or at least ~5 Hz) with a monotonic clock.
void brew_tick(brew_t *b, int64_t now_ms, const brew_reading_t *rd);
// The user's tap: Continue after the dose (zeroes the scale; needs a live reading), start a manual stage, finish an action or drawdown,
// or skip a pour when the scale can't finish it (e.g. lost for good).
void brew_confirm(brew_t *b);
// Explicitly start even without scale. Without initial tare the whole brew remains manual.
void brew_start(brew_t *b);
void brew_cancel(brew_t *b);
uint32_t brew_elapsed_ms(const brew_t *b);
