#include "bags.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define A "11111111-1111-1111-1111-111111111111"
#define B "22222222-2222-2222-2222-222222222222"
#define C "33333333-3333-3333-3333-333333333333"
#define COF "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa"

static const char *normal =
    "{\"items\":[{\"bag_id\":\"" A "\",\"coffee_id\":\"" COF "\",\"name\":\"Attikan\",\"roaster\":\"Blue Tokai\","
    "\"roast_date\":\"2026-11-20\",\"freshness\":\"peak\",\"remaining_g\":180,\"opened\":true,\"version\":3,"
    "\"updated_at\":\"x\",\"future_field\":{\"a\":1}}],\"next_cursor\":null}";
static const char *twin = // two bags, same coffee, different roast dates; one null coffee_id, unknown weight
    "{\"items\":[{\"bag_id\":\"" A "\",\"coffee_id\":\"" COF "\",\"name\":\"Attikan\",\"roaster\":\"R\",\"roast_date\":\"2026-11-01\",\"remaining_g\":50,\"opened\":true},"
    "{\"bag_id\":\"" B "\",\"coffee_id\":\"" COF "\",\"name\":\"Attikan\",\"roaster\":\"R\",\"roast_date\":\"2026-11-28\",\"remaining_g\":250,\"opened\":false},"
    "{\"bag_id\":\"" C "\",\"coffee_id\":null,\"name\":\"Gift bag\",\"roaster\":\"\",\"roast_date\":null,\"remaining_g\":null,\"opened\":false},"
    "{\"bag_id\":\"bad\",\"name\":\"Bad id\"}],\"next_cursor\":\"abc\"}";

int main(void)
{
    static bag_list_t l, c;
    assert(bags_interpret(200, normal, &l) == BAGS_OK);
    assert(l.count == 1 && !l.more && !strcmp(l.items[0].name, "Attikan"));
    assert(!strcmp(l.items[0].roast_date, "2026-11-20") && l.items[0].remaining_g == 180 && l.items[0].opened);

    assert(bags_interpret(200, "{\"items\":[],\"next_cursor\":null}", &l) == BAGS_OK && l.count == 0);

    assert(bags_interpret(200, twin, &l) == BAGS_OK);
    assert(l.count == 3 && l.more); // invalid id dropped; next_cursor means more
    assert(strcmp(l.items[0].id, l.items[1].id) && strcmp(l.items[0].roast_date, l.items[1].roast_date));
    assert(l.items[2].roast_date[0] == 0 && l.items[2].remaining_g == -1);

    assert(bags_interpret(200, "{not json", &l) == BAGS_ERROR);
    assert(bags_interpret(200, "{\"items\":5}", &l) == BAGS_ERROR);
    assert(bags_interpret(200, NULL, &l) == BAGS_ERROR);
    assert(bags_interpret(304, "", &l) == BAGS_NOT_MODIFIED);
    assert(bags_interpret(401, "{\"error\":\"not_linked\"}", &l) == BAGS_NOT_LINKED);
    assert(bags_interpret(-1, NULL, &l) == BAGS_ERROR && bags_interpret(500, "{}", &l) == BAGS_ERROR);

    // cache round trip, owner binding
    char fp[9], fp2[9], buf[8192], etag[81];
    bags_fingerprint("aaaa", fp);bags_fingerprint("aaab", fp2);
    assert(strcmp(fp, fp2) && strlen(fp) == 8);
    assert(bags_interpret(200, twin, &l) == BAGS_OK);
    assert(bags_cache_dump(&l, fp, "\"v7\"", buf, sizeof buf) > 0);
    assert(bags_cache_dump(&l, fp, "e", buf, 10) == 0);
    assert(bags_cache_load(buf, fp, &c, etag) && c.count == 3 && c.more && !strcmp(etag, "\"v7\""));
    assert(!strcmp(c.items[1].roast_date, "2026-11-28") && c.items[2].remaining_g == -1);
    assert(!bags_cache_load(buf, fp2, &c, etag));
    assert(!bags_cache_load("garbage", fp, &c, etag));
    // freezer view and the line under a bag's name
    static const char *frozen = "{\"items\":[{\"bag_id\":\"" A "\",\"name\":\"Kaapi\",\"roaster\":\"R\",\"storage_location\":\"freezer\",\"freshness\":\"frozen\",\"remaining_g\":0}],\"next_cursor\":null}";
    char line[200], tiny[8];
    assert(bags_interpret(200, frozen, &l) == BAGS_OK && !strcmp(l.items[0].storage, "freezer"));
    bags_subline(&l.items[0], line, sizeof line);
    assert(!strcmp(line, "R | Unopened"));
    assert(bags_interpret(200, normal, &l) == BAGS_OK && l.items[0].storage[0] == 0);
    bags_subline(&l.items[0], line, sizeof line);
    assert(!strcmp(line, "Blue Tokai | Opened | At its best | roasted 2026-11-20 | 180 g left"));
    bags_subline(&l.items[0], tiny, sizeof tiny);
    assert(strlen(tiny) == 7);
    assert(bags_cache_dump(&l, fp, "e", buf, sizeof buf) > 0 && bags_cache_load(buf, fp, &c, etag) && !strcmp(c.items[0].freshness, "peak"));
    puts("bags_test ok");
    return 0;
}
