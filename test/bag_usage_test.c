#undef NDEBUG
#include "bag_usage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    char id[37], body[256];
    bag_usage_event_id("0123456789abcdef0123456789abcdef", id);
    assert(!strcmp(id, "01234567-89ab-4def-8123-456789abcdef"));
    for (const char *c = "0123456789abcdef"; *c; ++c) { // variant digit is always 8, 9, a or b
        char r[33] = "ffffffffffffffffffffffffffffffff";
        r[16] = *c;
        bag_usage_event_id(r, id);
        assert(strlen(id) == 36 && id[14] == '4' && strchr("89ab", id[19]));
    }

    bag_use_t u = {.bag_id = "11111111-1111-4111-8111-111111111111", .dose_g = 15.5f, .brewed_at = 1765866600};
    strcpy(u.event_id, "01234567-89ab-4def-8123-456789abcdef");
    assert(bag_usage_body(&u, body, sizeof body));
    assert(!strcmp(body, "{\"event_id\":\"01234567-89ab-4def-8123-456789abcdef\",\"bag_id\":\"11111111-1111-4111-8111-111111111111\",\"dose_g\":15.5,\"brewed_at\":\"2025-12-16T06:30:00Z\"}"));
    assert(!bag_usage_body(&u, body, 40));
    u.brewed_at = 0; // clock not set: the server uses its own time
    assert(bag_usage_body(&u, body, sizeof body) && !strstr(body, "brewed_at"));

    bag_uses_t l = {0};
    bag_usage_add(&l, &u);
    bag_usage_add(&l, &u); // deduct -> don't -> deduct again
    assert(l.count == 1);
    assert(!bag_usage_next(&l, u.event_id)); // held while the end screen is open
    assert(bag_usage_next(&l, "") == &l.items[0]);
    assert(bag_usage_remove(&l, u.event_id) && !bag_usage_remove(&l, u.event_id) && l.count == 0);

    for (int i = 0; i < USAGE_MAX + 2; ++i) { snprintf(u.event_id, sizeof u.event_id, "e%d", i); bag_usage_add(&l, &u); }
    assert(l.count == USAGE_MAX && !strcmp(l.items[0].event_id, "e2") && !strcmp(l.items[USAGE_MAX - 1].event_id, "e17"));
    assert(!strcmp(bag_usage_next(&l, "e2")->event_id, "e3"));
    assert(bag_usage_remove(&l, "e17") && l.count == USAGE_MAX - 1);

    assert(bag_usage_settled(200) && bag_usage_settled(400));
    int keep[] = {-1, 401, 404, 429, 500, 503}; // 404 = a server without this endpoint yet
    for (size_t i = 0; i < sizeof keep / sizeof *keep; ++i) assert(!bag_usage_settled(keep[i]));
    puts("bag_usage: all tests passed");
}
