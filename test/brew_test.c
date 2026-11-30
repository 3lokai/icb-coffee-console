// Host check for main/brew.c and the bundled recipes:
//   cc -std=c11 -Wall -Imain test/brew_test.c main/brew.c main/recipes.c main/flow.c -lm -o /tmp/brew_test && /tmp/brew_test
// Weight traces are synthetic 14 Hz scale readings run through flow.c, like the real scale path.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "brew.h"
#include "flow.h"

static brew_t b;
static brew_event_t evs[512];
static int nev;
static flow_t f;
static int64_t t;
static float g;
static bool live = true;

static void on_ev(brew_t *bb, brew_event_t ev, void *ctx)
{
    (void)bb, (void)ctx;
    assert(nev < 512);
    evs[nev++] = ev;
}

static int count(brew_event_t ev)
{
    int n = 0;
    for (int i = 0; i < nev; ++i) n += evs[i] == ev;
    return n;
}

// Advance ms milliseconds of scale readings while weight rises at rate g/s.
static void run(float rate, int ms)
{
    for (int e = 0; e < ms; e += 71) {
        t += 71;
        g += rate * 0.071f;
        flow_add(&f, t, g);
        brew_reading_t rd = {g, f.flow_gps, f.stable, live};
        brew_tick(&b, t, &rd);
    }
}

// Pour until the stage changes; fail if it takes over 2 minutes.
static void pour_stage(float rate)
{
    int s = b.stage;
    for (int i = 0; b.stage == s && b.phase == BREW_RUNNING; ++i) {
        assert(i < 2000);
        run(rate, 71);
    }
}

static void start(const recipe_t *r)
{
    nev = 0;
    t = 1000000; // arbitrary monotonic origin
    g = 0;
    live = true;
    flow_reset(&f);
    assert(brew_begin(&b, r, on_ev, NULL) == NULL);
    g = r->dose;
    run(0, 1500);
    brew_confirm(&b);
    assert(b.phase == BREW_RUNNING && brew_elapsed_ms(&b) == 0 && b.water_g == 0);
}

static void test_validator(void)
{
    for (int i = 0; i < bundled_recipe_count; ++i) {
        const char *err = recipe_validate(&bundled_recipes[i]);
        if (err) printf("%s: %s\n", bundled_recipes[i].brewer, err);
        assert(!err);
    }
    const recipe_t *good = &bundled_recipes[1]; // Neo: bloom 45, wait, 150, wait, 250, drawdown
    recipe_t r;
#define BAD(mutation)                       \
    do {                                    \
        r = *good;                          \
        mutation;                           \
        assert(recipe_validate(&r) != NULL); \
    } while (0)
    assert(recipe_validate(NULL));
    BAD(r.stage_count = 0);
    BAD(r.stage_count = RECIPE_MAX_STAGES + 1);
    BAD(r.dose = NAN);
    BAD(r.dose = 0);
    BAD(r.target_water = INFINITY);
    BAD(r.temperature = 120);
    BAD(r.name[0] = 0);
    BAD(memset(r.brewer, 'x', sizeof r.brewer)); // unterminated
    BAD(memset(r.stages[0].instructions, 'x', RECIPE_TEXT_LEN));
    BAD(r.stages[0].type = STAGE_TYPE_COUNT);
    BAD(r.stages[0].type = (stage_type_t)-1);
    BAD(r.stages[0].start = START_COUNT);
    BAD(r.stages[2].target_weight = 45);   // pour doesn't rise
    BAD(r.stages[2].target_weight = 300);  // beyond target water
    BAD(r.stages[4].target_weight = 240);  // last pour short of target water
    BAD(r.stages[1].duration_s = 0);       // wait without duration
    BAD(r.stages[1].duration_s = RECIPE_MAX_S + 1);
    BAD(r.stages[2].target_flow = -1);
    BAD((r.stages[3].type = STAGE_ACTION, r.stages[3].instructions[0] = 0)); // action without text
    BAD((r.stages[1].start = START_AT_TIME, r.stages[1].start_at_s = 60,
         r.stages[3].start = START_AT_TIME, r.stages[3].start_at_s = 30)); // time goes backwards
    BAD(r.stage_count = 4);                // drops the last pour: water never reached
}

static void test_full_brew(void)
{
    start(&bundled_recipes[1]); // Neo
    assert(b.stage == 0 && b.stage_active && count(EV_STAGE_START) == 1);
    pour_stage(4);                                 // bloom to 45
    assert(count(EV_APPROACHING) == 1 && count(EV_TARGET_REACHED) == 1);
    assert(b.stage == 1 && b.stage_active);        // wait started right away
    run(0, 34000);
    assert(b.stage == 1);
    run(0, 1100);
    assert(b.stage == 2);                          // pour to 150, 8 g/s against a 5 g/s target
    pour_stage(8);
    assert(count(EV_FLOW_HIGH) == 1);
    run(0, 10100);
    assert(b.stage == 4);
    pour_stage(4.5f);
    assert(count(EV_FLOW_HIGH) == 1 && count(EV_TARGET_REACHED) == 3);
    assert(b.water_g >= 250 && b.water_g < 251);
    run(0, 90000);
    assert(b.stage == 5 && b.phase == BREW_RUNNING); // drawdown runs until Done: the timer keeps going
    brew_confirm(&b);
    assert(b.phase == BREW_DONE && count(EV_COMPLETE) == 1 && count(EV_STAGE_START) == 6);

    // Elapsed time freezes at completion; ticks after the end are ignored.
    uint32_t end = brew_elapsed_ms(&b);
    run(0, 5000);
    assert(brew_elapsed_ms(&b) == end);
    // Log covers the brew at 200 ms with stage timings in order.
    assert(b.log.interval_ms == BREW_LOG_MS);
    for (int i = 1; i < b.log.count; ++i) assert(b.log.t_ms[i] - b.log.t_ms[i - 1] < BREW_LOG_MS + 71);
    assert(end - b.log.t_ms[b.log.count - 1] < BREW_LOG_MS + 71);
    assert(fabsf(b.log.water_g[b.log.count - 1] - b.water_g) < 0.5f);
    for (int i = 1; i < 6; ++i) assert(b.log.stage_start_ms[i] >= b.log.stage_end_ms[i - 1]);
}

static void test_dose(void)
{
    // The user weighs coffee before grinding and enters it; Continue zeroes whatever is on the scale.
    nev = 0;
    flow_reset(&f);
    assert(brew_begin(&b, &bundled_recipes[1], on_ev, NULL) == NULL);
    assert(b.dose == bundled_recipes[1].dose);
    brew_confirm(&b);
    assert(b.phase == BREW_DOSE); // no reading yet
    live = false;
    g = 380;
    run(0, 3000);
    brew_confirm(&b);
    assert(b.phase == BREW_DOSE && count(EV_SCALE_LOST) == 1); // nothing live to zero on
    live = true;
    run(0, 71);
    b.dose = 15.4f;
    brew_confirm(&b);
    assert(b.phase == BREW_RUNNING && b.tare_g == 380 && b.water_g == 0 && b.dose == 15.4f);
}

// Replays the real Hario Switch brew (test/traces) with the user's taps at the recorded times.
// Run from the repo root.
static void test_recorded_trace(void)
{
    FILE *fp = fopen("test/traces/switch-2026-10-06.csv", "r");
    assert(fp);
    start(&bundled_recipes[0]);
    int64_t t0 = t;
    // 'Open the Switch' Done and the drawdown's Done. The recorded 'Close the Switch' tap at
    // 34133 is left out: pouring now completes that action.
    const uint32_t taps[] = {122691, 182727};
    int tap = 0;
    char line[96];
    while (fgets(line, sizeof(line), fp)) {
        unsigned ms;
        float water;
        if (line[0] == '#' || sscanf(line, "%u,%f", &ms, &water) != 2) continue;
        if (tap < 2 && ms >= taps[tap]) {
            brew_confirm(&b);
            ++tap;
        }
        t = t0 + ms;
        g = bundled_recipes[0].dose + water;
        flow_add(&f, t, g);
        brew_reading_t rd = {g, f.flow_gps, f.stable, true};
        brew_tick(&b, t, &rd);
    }
    fclose(fp);
    // The trace is 200 ms water, not raw 14 Hz, so flow differs slightly: the device warned
    // twice, the second at 7.9 g/s against a 7.8 threshold.
    assert(b.phase == BREW_DONE && count(EV_TARGET_REACHED) == 2 && count(EV_FLOW_HIGH) >= 1);
    // The bloom now ends when 50 g is reached (~20 s), and the 30 s wait runs from there.
    const uint32_t *e = b.log.stage_end_ms;
    assert(e[0] > 0 && e[0] < 10000 && e[1] > e[0] && e[1] < 25000);
    assert(abs((int)(e[2] - e[1]) - 30000) <= 300);
    // Later stages end as logged on the device, within a 200 ms sample (+ a tick).
    const uint32_t ends[] = {0, 0, 0, 104018, 122691, 182727};
    for (int i = 3; i < 6; ++i) {
        if (abs((int)b.log.stage_end_ms[i] - (int)ends[i]) > 300) printf("stage %d end %u vs %u\n", i, (unsigned)b.log.stage_end_ms[i], (unsigned)ends[i]);
        assert(abs((int)b.log.stage_end_ms[i] - (int)ends[i]) <= 300);
    }
}

static void test_scale_loss(void)
{
    start(&bundled_recipes[1]);
    run(4, 3000); // bloom under way
    live = false;
    run(10, 10000); // weight that arrives stale must not finish the pour
    assert(count(EV_SCALE_LOST) == 1 && b.stage == 0 && b.flow_gps == 0);
    int logged = b.log.count;
    run(0, 1000);
    assert(b.log.count == logged); // stale readings aren't logged
    live = true;
    run(0, 71);
    assert(count(EV_SCALE_BACK) == 1 && count(EV_TARGET_REACHED) == 1 && b.stage == 1);

    // Lost for good during a pour: the user can skip it.
    run(0, 36000);
    assert(b.stage == 2);
    live = false;
    run(0, 1000);
    brew_confirm(&b);
    assert(b.stage == 3 && b.stage_active); // wait runs on the clock without the scale
    run(0, 10100);
    assert(b.stage == 4);
}

static void test_negative_weight(void)
{
    start(&bundled_recipes[1]);
    g -= 300; // brewer lifted off
    run(0, 3000);
    assert(b.stage == 0 && count(EV_TARGET_REACHED) == 0 && count(EV_APPROACHING) == 0);
}

static void test_manual_and_timed(void)
{
    start(&bundled_recipes[0]); // Switch: action, bloom 50, wait 30, pour 240, open at 2:00, drawdown
    run(0, 10000);
    assert(b.stage == 0 && b.stage_active); // action waits for the tap...
    run(2, 1000);
    assert(b.stage == 0);                   // ...ignores a 2 g wobble...
    run(2, 1000);
    assert(b.stage == 1);                   // ...and ends once pouring starts
    pour_stage(4);
    run(0, 30100);
    pour_stage(6);
    assert(b.stage == 4 && !b.stage_active); // waiting for 2:00
    while (brew_elapsed_ms(&b) < 119900) run(0, 71);
    assert(!b.stage_active);
    run(0, 200);
    assert(b.stage == 4 && b.stage_active && brew_elapsed_ms(&b) >= 120000);
    run(0, 5000);
    assert(b.stage == 4); // still needs the tap
    brew_confirm(&b);
    run(0, 60100);
    brew_confirm(&b);
    assert(b.phase == BREW_DONE);

    // A manual start condition needs one tap to start and another to finish.
    static recipe_t r;
    r = bundled_recipes[2]; // AeroPress
    r.stages[1].start = START_MANUAL;
    start(&r);
    pour_stage(5);
    assert(b.stage == 1 && !b.stage_active);
    brew_confirm(&b);
    assert(b.stage_active);
    brew_confirm(&b);
    assert(b.stage == 2 && b.stage_active);
}

static void test_stale_overshoot(void)
{
    // Overshoot a first pour; the old weight must not finish a later pour while offline.
    recipe_t r = bundled_recipes[1];
    r.stages[0].target_weight = 45;
    r.stages[1].duration_s = 1;
    r.stages[2].target_weight = 50;
    start(&r);
    g += 60;
    run(0, 71);
    assert(b.stage == 1 && count(EV_TARGET_REACHED) == 1);
    live = false;
    run(0, 1500);
    assert(b.stage == 2 && count(EV_TARGET_REACHED) == 1);
    live = true;
    run(0, 71);
    assert(b.stage == 3 && count(EV_TARGET_REACHED) == 2);
}

static void test_cancel(void)
{
    start(&bundled_recipes[1]);
    run(4, 2000);
    brew_cancel(&b);
    assert(b.phase == BREW_CANCELLED && count(EV_CANCELLED) == 1);
    int n = nev;
    run(10, 20000);
    brew_confirm(&b);
    brew_cancel(&b);
    assert(nev == n);
}

static void test_long_log(void)
{
    start(&bundled_recipes[0]); // stays on the first action until tapped
    // Keep the first action waiting while injecting deterministic flow samples.
    for (int i = 1; i * 71 <= 30 * 60 * 1000 + 70; ++i) {
        t += 71;
        brew_reading_t rd = {g, (float)(i % 11), true, true};
        brew_tick(&b, t, &rd);
    }
    assert(b.log.count <= BREW_LOG_CAP && b.log.interval_ms == BREW_LOG_MS * 4);
    assert(b.log.t_ms[0] == 0 && brew_elapsed_ms(&b) - b.log.t_ms[b.log.count - 1] < b.log.interval_ms + 71);
    for (int i = 1; i < b.log.count; ++i) {
        assert(b.log.t_ms[i] > b.log.t_ms[i - 1]);
        assert(b.log.flow_gps[i] == (float)((b.log.t_ms[i] / 71) % 11));
    }
}

static void test_manual_start(void)
{
    recipe_t r=bundled_recipes[1];
    nev=0; t=1000; live=false;g=0;
    assert(!brew_begin(&b,&r,on_ev,NULL));
    run(0,71);brew_start(&b);
    assert(b.phase==BREW_RUNNING&&b.manual_start&&!b.water_valid);
    assert(b.log.count==0&&b.stage==0);
    brew_confirm(&b);assert(b.stage==1);
    brew_confirm(&b);assert(b.stage==1); // cannot skip timed wait
    run(0,36000);assert(b.stage==2);
    live=true;g=500;run(0,1000); // reconnect without original tare cannot auto-advance
    assert(b.stage==2&&!b.live&&!b.water_valid&&b.log.count==0);
    brew_confirm(&b);assert(b.stage==3);
    run(0,11000);assert(b.stage==4);
    brew_confirm(&b);assert(b.stage==5);
    brew_confirm(&b);assert(b.phase==BREW_DONE&&!b.water_valid&&b.log.count==0);
    assert(brew_elapsed_ms(&b)>=47000);
}

static void test_recipe_adjust(void)
{
    const recipe_t *base=&bundled_recipes[1];
    recipe_t r;
    assert(!recipe_adjust(&r,base,18,300,91));
    assert(r.dose==18&&r.target_water==300&&r.temperature==91);
    assert(fabsf(r.stages[0].target_weight-54)<.01f);
    assert(fabsf(r.stages[2].target_weight-180)<.01f);
    assert(r.stages[4].target_weight==300);
    assert(r.stages[1].duration_s==base->stages[1].duration_s);
    assert(base->dose==15&&base->target_water==250);
    assert(recipe_adjust(&r,base,0,300,91));
}

int main(void)
{
    test_manual_start();
    test_recipe_adjust();
    test_validator();
    test_full_brew();
    test_dose();
    test_recorded_trace();
    test_scale_loss();
    test_stale_overshoot();
    test_negative_weight();
    test_manual_and_timed();
    test_cancel();
    test_long_log();
    puts("brew_test OK");
    return 0;
}
