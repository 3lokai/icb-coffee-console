#include "recipe_json.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

static const char *const TYPES[STAGE_TYPE_COUNT] = {"bloom", "pour", "wait", "drawdown", "action"};
static const char *const STARTS[START_COUNT] = {"after_previous", "at_time", "manual"};
static char msg[96];

static const char *fail(int stage, const char *what, const char *key)
{
    if (stage < 0) snprintf(msg, sizeof(msg), "%s \"%s\"", what, key);
    else snprintf(msg, sizeof(msg), "stage %d: %s \"%s\"", stage + 1, what, key);
    return msg;
}

static int lookup(const char *s, const char *const *names, int n)
{
    for (int i = 0; i < n; ++i)
        if (!strcmp(s, names[i])) return i;
    return -1;
}

// The UI fonts are ASCII only: anything else would show as gaps on screen.
static bool text(const cJSON *v, char *dst, size_t size)
{
    if (!cJSON_IsString(v) || strlen(v->valuestring) >= size) return false;
    for (const char *c = v->valuestring; *c; ++c)
        if (*c < 0x20 || *c > 0x7e) return false;
    strcpy(dst, v->valuestring);
    return true;
}

static bool number(const cJSON *v, float *dst)
{
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble)) return false;
    *dst = (float)v->valuedouble;
    return true;
}

static bool seconds(const cJSON *v, uint16_t *dst)
{
    if (!cJSON_IsNumber(v) || v->valuedouble < 0 || v->valuedouble > RECIPE_MAX_S ||
        v->valuedouble != floor(v->valuedouble))
        return false;
    *dst = (uint16_t)v->valuedouble;
    return true;
}

static const char *stage_from_json(const cJSON *o, int i, stage_t *s)
{
    if (!cJSON_IsObject(o)) return fail(i, "not an object", "");
    bool typed = false;
    for (const cJSON *v = o->child; v; v = v->next) {
        const char *k = v->string;
        int e;
        bool ok;
        if (!strcmp(k, "type")) {
            ok = cJSON_IsString(v) && (e = lookup(v->valuestring, TYPES, STAGE_TYPE_COUNT)) >= 0;
            if (ok) {
                s->type = e;
                typed = true;
            }
        } else if (!strcmp(k, "start")) {
            ok = cJSON_IsString(v) && (e = lookup(v->valuestring, STARTS, START_COUNT)) >= 0;
            if (ok) s->start = e;
        } else if (!strcmp(k, "start_at")) ok = seconds(v, &s->start_at_s);
        else if (!strcmp(k, "duration")) ok = seconds(v, &s->duration_s);
        else if (!strcmp(k, "target_weight")) ok = number(v, &s->target_weight);
        else if (!strcmp(k, "target_flow")) ok = number(v, &s->target_flow);
        else if (!strcmp(k, "instructions")) ok = text(v, s->instructions, sizeof(s->instructions));
        else return fail(i, "unknown key", k);
        if (!ok) return fail(i, "bad value for", k);
    }
    return typed ? NULL : fail(i, "missing", "type");
}

const char *recipe_from_json(const char *json, recipe_t *out)
{
    memset(out, 0, sizeof(*out));
    cJSON *root = cJSON_Parse(json);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return "not a JSON object";
    }
    const char *err = NULL;
    unsigned seen = 0; // bits: name, brewer, dose, target_water, temperature, stages
    for (const cJSON *v = root->child; v && !err; v = v->next) {
        const char *k = v->string;
        bool ok;
        if (!strcmp(k, "name")) {
            ok = text(v, out->name, sizeof(out->name));
            seen |= 1;
        } else if (!strcmp(k, "brewer")) {
            ok = text(v, out->brewer, sizeof(out->brewer));
            seen |= 2;
        } else if (!strcmp(k, "dose")) {
            ok = number(v, &out->dose);
            seen |= 4;
        } else if (!strcmp(k, "target_water")) {
            ok = number(v, &out->target_water);
            seen |= 8;
        } else if (!strcmp(k, "temperature")) {
            ok = number(v, &out->temperature);
            seen |= 16;
        }
        else if (!strcmp(k, "grind")) ok = text(v, out->grind, sizeof(out->grind));
        else if (!strcmp(k, "prepare")) ok = text(v, out->prepare, sizeof(out->prepare));
        else if (!strcmp(k, "source")) ok = cJSON_IsString(v); // credit; not shown on the device
        else if (!strcmp(k, "stages")) {
            seen |= 32;
            int n = cJSON_GetArraySize(v);
            ok = cJSON_IsArray(v) && n >= 1 && n <= RECIPE_MAX_STAGES;
            if (ok) {
                out->stage_count = (uint8_t)n;
                int i = 0;
                for (const cJSON *s = v->child; s && !err; s = s->next, ++i)
                    err = stage_from_json(s, i, &out->stages[i]);
            }
        } else {
            err = fail(-1, "unknown key", k);
            break;
        }
        if (!ok && !err) err = fail(-1, "bad value for", k);
    }
    cJSON_Delete(root);
    if (!err && seen != 63) err = "missing name, brewer, dose, target_water, temperature or stages";
    return err;
}
