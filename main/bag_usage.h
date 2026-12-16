#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
// Doses waiting to be taken off ICB bags. Saved on the device before anything is sent, so brewing never needs the network.
#define USAGE_MAX 16
typedef struct {
    char event_id[37]; // one per brew, resent unchanged: the server counts it once
    char bag_id[37];
    float dose_g;
    int64_t brewed_at; // unix seconds; 0 when the clock was not set
} bag_use_t;
typedef struct { int count; bag_use_t items[USAGE_MAX]; } bag_uses_t;

// Pure list logic (test/bag_usage_test.c).
// Brew record id (32 hex) -> UUIDv4 text.
void bag_usage_event_id(const char *record_id, char out[37]);
// Oldest is dropped when full.
void bag_usage_add(bag_uses_t *l, const bag_use_t *u);
bool bag_usage_remove(bag_uses_t *l, const char *event_id);
// Oldest entry that is not `held`; NULL if none.
const bag_use_t *bag_usage_next(const bag_uses_t *l, const char *held);
bool bag_usage_body(const bag_use_t *u, char *out, size_t cap);
// The server settled it: 200, or 400 for a record it will never accept. Anything else is kept and retried.
bool bag_usage_settled(int http);

// Saved queue (bag_usage_store.c). Safe from any task after start.
void usage_store_start(void);
// Saves the dose and holds it back from sending until usage_store_release(). False if it could not be saved.
bool usage_store_put(const bag_use_t *u);
void usage_store_drop(const char *event_id);
void usage_store_release(void);
bool usage_store_next(bag_use_t *out);
