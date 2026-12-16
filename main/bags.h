#pragma once
// Platform bag list (GET /v1/console/bags): parse + compact SD cache. Pure C, host-tested.
#include <stdbool.h>
#include <stddef.h>

#define BAGS_MAX 12 // one page; the API limit parameter is set to the same
typedef struct {
    char id[37], name[121], roaster[81], roast_date[11]; // roast_date "" when unknown
    int remaining_g;                                     // -1 when unknown
    bool opened;
    char freshness[12]; // resting | peak | past_peak | frozen | unknown; "" when absent
    char storage[8];    // shelf | freezer; "" from a server without the freezer view
} bag_t;
typedef struct { int count; bool more; bag_t items[BAGS_MAX]; } bag_list_t;

typedef enum { BAGS_OK, BAGS_NOT_MODIFIED, BAGS_NOT_LINKED, BAGS_ERROR } bags_result_t;
// Classify an HTTP status (-1 = transport failure) and body. Fills *out only for BAGS_OK.
bags_result_t bags_interpret(int status, const char *body, bag_list_t *out);

// Cache is bound to the linked token by a short non-reversible fingerprint (8 hex chars).
void bags_fingerprint(const char *token, char out[9]);
// Serialize for the SD cache; returns length, or 0 if buf is too small.
size_t bags_cache_dump(const bag_list_t *l, const char fp[9], const char *etag, char *buf, size_t cap);
// Parse a cache file. False if malformed or bound to another owner; etag is "" if absent.
bool bags_cache_load(const char *json, const char fp[9], bag_list_t *out, char etag[81]);
// "Roaster | Opened | At its best | roasted 2026-11-20 | 180 g left", in the mobile app's words; unknown parts are left out.
void bags_subline(const bag_t *b, char *out, size_t cap);
