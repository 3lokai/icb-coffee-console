#include "bags.h"
#include "ascii_fold.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static bool uuid_ok(const char *s)
{
    return strlen(s) == 36 && strspn(s, "0123456789abcdef-") == 36;
}
static void text(char *dst, size_t cap, const cJSON *v)
{
    if (cJSON_IsString(v)) ascii_fold(dst, cap, v->valuestring); else *dst = 0;
}
// Unknown fields are ignored. coffee_id is deliberately not kept: a bag is never inferred from it.
static void parse_items(const cJSON *arr, bag_list_t *out)
{
    const cJSON *v;
    cJSON_ArrayForEach(v, arr) {
        if (out->count == BAGS_MAX) { out->more = true; break; }
        bag_t *b = &out->items[out->count];
        const cJSON *g = cJSON_GetObjectItemCaseSensitive(v, "remaining_g");
        const cJSON *o = cJSON_GetObjectItemCaseSensitive(v, "opened");
        text(b->id, sizeof b->id, cJSON_GetObjectItemCaseSensitive(v, "bag_id"));
        text(b->name, sizeof b->name, cJSON_GetObjectItemCaseSensitive(v, "name"));
        text(b->roaster, sizeof b->roaster, cJSON_GetObjectItemCaseSensitive(v, "roaster"));
        text(b->roast_date, sizeof b->roast_date, cJSON_GetObjectItemCaseSensitive(v, "roast_date"));
        text(b->freshness, sizeof b->freshness, cJSON_GetObjectItemCaseSensitive(v, "freshness"));
        text(b->storage, sizeof b->storage, cJSON_GetObjectItemCaseSensitive(v, "storage_location"));
        b->remaining_g = cJSON_IsNumber(g) && g->valuedouble >= 0 && g->valuedouble <= 100000 ? (int)g->valuedouble : -1;
        b->opened = cJSON_IsTrue(o);
        if (uuid_ok(b->id) && b->name[0]) ++out->count;
    }
}
bags_result_t bags_interpret(int status, const char *body, bag_list_t *out)
{
    if (status == 304) return BAGS_NOT_MODIFIED;
    if (status == 401) return BAGS_NOT_LINKED;
    if (status != 200 || !body) return BAGS_ERROR;
    cJSON *root = cJSON_Parse(body);
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "items");
    bags_result_t r = BAGS_ERROR;
    if (cJSON_IsArray(arr)) {
        memset(out, 0, sizeof *out);
        parse_items(arr, out);
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(root, "next_cursor");
        if (cJSON_IsString(n)) out->more = true;
        r = BAGS_OK;
    }
    cJSON_Delete(root);
    return r;
}
void bags_fingerprint(const char *token, char out[9])
{
    uint32_t h = 2166136261u; // FNV-1a: only 32 bits of a 256-bit token, not recoverable
    for (; *token; ++token) h = (h ^ (unsigned char)*token) * 16777619u;
    snprintf(out, 9, "%08x", (unsigned)h);
}
size_t bags_cache_dump(const bag_list_t *l, const char fp[9], const char *etag, char *buf, size_t cap)
{
    cJSON *root = cJSON_CreateObject(), *arr = cJSON_AddArrayToObject(root, "items");
    cJSON_AddStringToObject(root, "fp", fp);
    cJSON_AddStringToObject(root, "etag", etag);
    cJSON_AddBoolToObject(root, "more", l->more);
    for (int i = 0; i < l->count; ++i) {
        const bag_t *b = &l->items[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "bag_id", b->id);
        cJSON_AddStringToObject(o, "name", b->name);
        cJSON_AddStringToObject(o, "roaster", b->roaster);
        if (b->roast_date[0]) cJSON_AddStringToObject(o, "roast_date", b->roast_date);
        if (b->remaining_g >= 0) cJSON_AddNumberToObject(o, "remaining_g", b->remaining_g);
        cJSON_AddBoolToObject(o, "opened", b->opened);
        if (b->freshness[0]) cJSON_AddStringToObject(o, "freshness", b->freshness);
        cJSON_AddItemToArray(arr, o);
    }
    char *s = cJSON_PrintUnformatted(root);
    size_t n = s ? strlen(s) : 0;
    if (n >= cap) n = 0; else if (n) memcpy(buf, s, n + 1);
    cJSON_free(s);
    cJSON_Delete(root);
    return n;
}
bool bags_cache_load(const char *json, const char fp[9], bag_list_t *out, char etag[81])
{
    cJSON *root = cJSON_Parse(json);
    const cJSON *f = cJSON_GetObjectItemCaseSensitive(root, "fp");
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "items");
    bool ok = cJSON_IsString(f) && !strcmp(f->valuestring, fp) && cJSON_IsArray(arr);
    if (ok) {
        const cJSON *e = cJSON_GetObjectItemCaseSensitive(root, "etag");
        snprintf(etag, 81, "%s", cJSON_IsString(e) ? e->valuestring : "");
        memset(out, 0, sizeof *out);
        parse_items(arr, out);
        out->more = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "more"));
    }
    cJSON_Delete(root);
    return ok;
}
void bags_subline(const bag_t *b, char *out, size_t cap)
{
    const char *fresh = !strcmp(b->freshness, "resting") ? "Resting" : !strcmp(b->freshness, "peak") ? "At its best"
                      : !strcmp(b->freshness, "past_peak") ? "Past its best" : "";
    char date[24] = "", left[24] = "";
    if (b->roast_date[0]) snprintf(date, sizeof date, "roasted %s", b->roast_date);
    if (b->remaining_g > 0) snprintf(left, sizeof left, "%d g left", b->remaining_g);
    const char *parts[] = {b->roaster, b->opened ? "Opened" : "Unopened", fresh, date, left};
    size_t n = 0;
    if (cap) out[0] = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts; ++i) {
        if (!parts[i][0] || n >= cap) continue;
        int w = snprintf(out + n, cap - n, "%s%s", n ? " | " : "", parts[i]);
        n += w > 0 ? (size_t)w : 0;
    }
}
