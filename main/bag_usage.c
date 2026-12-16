#include "bag_usage.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

void bag_usage_event_id(const char *id, char out[37])
{
    snprintf(out, 37, "%.8s-%.4s-4%.3s-%c%.3s-%.12s", id, id + 8, id + 13, "89ab"[id[16] & 3], id + 17, id + 20);
}
void bag_usage_add(bag_uses_t *l, const bag_use_t *u)
{
    bag_usage_remove(l, u->event_id);
    if (l->count == USAGE_MAX) bag_usage_remove(l, l->items[0].event_id);
    l->items[l->count++] = *u;
}
bool bag_usage_remove(bag_uses_t *l, const char *event_id)
{
    for (int i = 0; i < l->count; ++i) {
        if (strcmp(l->items[i].event_id, event_id)) continue;
        memmove(&l->items[i], &l->items[i + 1], (size_t)(--l->count - i) * sizeof(l->items[0]));
        return true;
    }
    return false;
}
const bag_use_t *bag_usage_next(const bag_uses_t *l, const char *held)
{
    for (int i = 0; i < l->count; ++i)
        if (strcmp(l->items[i].event_id, held)) return &l->items[i];
    return NULL;
}
bool bag_usage_body(const bag_use_t *u, char *out, size_t cap)
{
    char at[48] = "";
    time_t t = (time_t)u->brewed_at;
    struct tm tm;
    if (u->brewed_at > 0 && gmtime_r(&t, &tm)) strftime(at, sizeof(at), ",\"brewed_at\":\"%Y-%m-%dT%H:%M:%SZ\"", &tm);
    int n = snprintf(out, cap, "{\"event_id\":\"%s\",\"bag_id\":\"%s\",\"dose_g\":%.1f%s}", u->event_id, u->bag_id, (double)u->dose_g, at);
    return n > 0 && (size_t)n < cap;
}
bool bag_usage_settled(int http) { return http == 200 || http == 400; }
