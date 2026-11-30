#include "brew.h"

#include <math.h>
#include <string.h>

#define IN(x, lo, hi) (isfinite(x) && (x) >= (lo) && (x) <= (hi))

static bool str_ok(const char *s, size_t size, bool required)
{
    const char *end = memchr(s, 0, size);
    return end && (!required || end != s);
}

static bool is_pour(const stage_t *s)
{
    return s->type == STAGE_BLOOM || s->type == STAGE_POUR;
}

const char *recipe_validate(const recipe_t *r)
{
    if (!r) return "no recipe";
    if (!str_ok(r->name, sizeof r->name, true)) return "bad name";
    if (!str_ok(r->brewer, sizeof r->brewer, true)) return "bad brewer";
    if (!str_ok(r->grind, sizeof r->grind, false)) return "bad grind";
    if (!str_ok(r->prepare, sizeof r->prepare, false)) return "bad prepare";
    if (!IN(r->dose, 1, 100)) return "dose out of range";
    if (!IN(r->target_water, 10, 1000)) return "target water out of range";
    if (!IN(r->temperature, 0, 100)) return "temperature out of range";
    if (r->stage_count < 1 || r->stage_count > RECIPE_MAX_STAGES) return "bad stage count";

    float poured = 0;
    unsigned last_at = 0;
    for (int i = 0; i < r->stage_count; ++i) {
        const stage_t *s = &r->stages[i];
        if ((unsigned)s->type >= STAGE_TYPE_COUNT) return "bad stage type";
        if ((unsigned)s->start >= START_COUNT) return "bad start condition";
        if (!str_ok(s->instructions, sizeof s->instructions, s->type == STAGE_ACTION))
            return "bad instructions";
        if (s->duration_s > RECIPE_MAX_S || s->start_at_s > RECIPE_MAX_S) return "time out of range";
        if (s->start == START_AT_TIME) {
            if (s->start_at_s < last_at) return "start times go backwards";
            last_at = s->start_at_s;
        }
        if (!IN(s->target_flow, 0, 20)) return "flow out of range";
        if (is_pour(s)) {
            if (!IN(s->target_weight, poured + 1, r->target_water)) return "pour targets must rise within target water";
            poured = s->target_weight;
        }
        if (s->type == STAGE_WAIT && !s->duration_s) return "wait needs a duration";
    }
    if (fabsf(poured - r->target_water) > 0.5f) return "last pour must reach target water";
    return NULL;
}

const char *recipe_adjust(recipe_t *out,const recipe_t *base,float dose,float water,float temperature)
{
    if(!out||recipe_validate(base))return "invalid source recipe";
    if(!IN(dose,1,100)||!IN(water,10,1000)||!IN(temperature,0,100))return "quantity out of range";
    recipe_t candidate=*base;
    candidate.dose=dose;candidate.target_water=water;candidate.temperature=temperature;
    for(int i=0;i<candidate.stage_count;++i)
        if(is_pour(&candidate.stages[i]))
            candidate.stages[i].target_weight=base->stages[i].target_weight*water/base->target_water;
    const char *err=recipe_validate(&candidate);
    if(err)return err;
    *out=candidate;return NULL;
}

static void emit(brew_t *b, brew_event_t ev)
{
    if (b->cb) b->cb(b, ev, b->ctx);
}

uint32_t brew_elapsed_ms(const brew_t *b)
{
    return b->phase >= BREW_RUNNING ? (uint32_t)(b->now_ms - b->brew_start_ms) : 0;
}

static void log_sample(brew_t *b)
{
    brew_log_t *l = &b->log;
    uint32_t t = brew_elapsed_ms(b);
    if (!b->live || (l->count && t - l->t_ms[l->count - 1] < l->interval_ms)) return;
    if (l->count == BREW_LOG_CAP) {
        // Long brew: halve the resolution rather than lose the end of the graph.
        for (int i = 0; i < BREW_LOG_CAP / 2; ++i) {
            l->t_ms[i] = l->t_ms[2 * i];
            l->water_g[i] = l->water_g[2 * i];
            l->flow_gps[i] = l->flow_gps[2 * i];
        }
        l->count = BREW_LOG_CAP / 2;
        l->interval_ms *= 2;
        if (t - l->t_ms[l->count - 1] < l->interval_ms) return;
    }
    l->t_ms[l->count] = t;
    l->water_g[l->count] = b->water_g;
    l->flow_gps[l->count++] = b->flow_gps;
}

static void stage_begin(brew_t *b)
{
    b->stage_active = true;
    b->stage_start_ms = b->now_ms;
    b->stage_start_water = b->water_g;
    b->approaching = b->flow_high = false;
    b->log.stage_start_ms[b->stage] = brew_elapsed_ms(b);
    emit(b, EV_STAGE_START);
}

static void stage_end(brew_t *b)
{
    b->log.stage_end_ms[b->stage] = brew_elapsed_ms(b);
    b->stage_active = false;
    if (++b->stage == b->r->stage_count) {
        b->phase = BREW_DONE;
        emit(b, EV_COMPLETE);
    }
}

// Run start and end conditions until nothing more can happen at this instant.
static void advance(brew_t *b)
{
    while (b->phase == BREW_RUNNING) {
        const stage_t *s = &b->r->stages[b->stage];
        if (!b->stage_active) {
            if (s->start == START_MANUAL) return;
            if (s->start == START_AT_TIME && brew_elapsed_ms(b) < s->start_at_s * 1000u) return;
            stage_begin(b);
        }
        bool done = false;
        switch (s->type) {
        case STAGE_BLOOM:
        case STAGE_POUR:
            if (!b->live) return; // never advance or cue from a stale weight
            if (!b->approaching && b->water_g >= s->target_weight - BREW_APPROACH_G) {
                b->approaching = true;
                emit(b, EV_APPROACHING);
            }
            if (s->target_flow > 0) {
                if (!b->flow_high && b->flow_gps > s->target_flow * BREW_FLOW_HIGH) {
                    b->flow_high = true;
                    emit(b, EV_FLOW_HIGH);
                } else if (b->flow_high && b->flow_gps < s->target_flow) {
                    b->flow_high = false;
                }
            }
            if (b->water_g >= s->target_weight) {
                emit(b, EV_TARGET_REACHED);
                done = true;
            }
            break;
        case STAGE_WAIT:
            done = b->now_ms - b->stage_start_ms >= s->duration_s * 1000;
            break;
        case STAGE_ACTION: {
            // Pouring proves the action was done (seen on hardware: the user closed the Switch
            // and poured the bloom without tapping), so let the pour that follows take over.
            const stage_t *nx = b->stage + 1 < b->r->stage_count ? s + 1 : NULL;
            done = nx && is_pour(nx) && nx->start == START_AFTER_PREVIOUS && b->live &&
                   b->water_g >= b->stage_start_water + BREW_POUR_START_G;
            break;
        }
        default: // ACTION and DRAWDOWN end on brew_confirm; the brew timer runs until then
            break;
        }
        if (!done) return;
        stage_end(b);
    }
}

const char *brew_begin(brew_t *b, const recipe_t *r, brew_event_cb cb, void *ctx)
{
    const char *err = recipe_validate(r);
    if (err) return err;
    memset(b, 0, sizeof(*b));
    b->r = r;
    b->phase = BREW_DOSE;
    b->dose = r->dose;
    b->live = true; // so a scale that's already gone reports EV_SCALE_LOST on the first tick
    b->cb = cb;
    b->ctx = ctx;
    return NULL;
}

void brew_tick(brew_t *b, int64_t now_ms, const brew_reading_t *rd)
{
    if (b->phase != BREW_DOSE && b->phase != BREW_RUNNING) return;
    b->now_ms = now_ms;
    bool usable = rd->live && !(b->phase == BREW_RUNNING && b->manual_start);
    if (usable != b->live) {
        b->live = usable;
        emit(b, b->live ? EV_SCALE_BACK : EV_SCALE_LOST);
    }
    if (b->live) { // stale readings never update water, so nothing weight-based can progress
        b->water_g = rd->grams - b->tare_g;
        if(b->phase==BREW_RUNNING)b->water_valid=true;
        b->flow_gps = rd->flow_gps;
    } else {
        b->flow_gps = 0;
        if(b->phase==BREW_RUNNING)b->water_valid=false;
    }
    if (b->phase == BREW_DOSE) return;
    log_sample(b);
    advance(b);
}

void brew_start(brew_t *b)
{
    if(b->phase!=BREW_DOSE||!b->now_ms)return;
    b->tare_valid=b->live;
    b->manual_start=!b->live;
    b->tare_g=b->live?b->water_g:0;
    b->water_g=0;b->water_valid=b->live;
    b->brew_start_ms=b->now_ms;
    b->phase=BREW_RUNNING;
    b->log.interval_ms=BREW_LOG_MS;
    log_sample(b);
    advance(b);
}

void brew_confirm(brew_t *b)
{
    if (b->phase == BREW_DOSE) {
        if (!b->live || !b->now_ms) return;
        brew_start(b);
        return;
    } else if (b->phase == BREW_RUNNING) {
        if (b->stage_active) {
            const stage_t *s=&b->r->stages[b->stage];
            if(s->type==STAGE_WAIT || (is_pour(s)&&b->live))return;
            if(is_pour(s))b->water_valid=false;
            stage_end(b);
        }
        else if (b->r->stages[b->stage].start == START_MANUAL) stage_begin(b);
    }
    advance(b);
}

void brew_cancel(brew_t *b)
{
    if (b->phase != BREW_DOSE && b->phase != BREW_RUNNING) return;
    b->phase = BREW_CANCELLED;
    emit(b, EV_CANCELLED);
}
