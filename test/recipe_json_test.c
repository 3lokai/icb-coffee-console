// Host test: cc -std=c11 -Wall -Imain -Imanaged_components/espressif__cjson/cJSON test/recipe_json_test.c
//   main/recipe_json.c main/brew.c managed_components/espressif__cjson/cJSON/cJSON.c -lm
// Run from the repo root: it also checks every recipe file in assets/recipes/.
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recipe_json.h"

static const char *parse(const char *json)
{
    static recipe_t r;
    const char *err = recipe_from_json(json, &r);
    return err ? err : recipe_validate(&r);
}

#define BASE "\"name\":\"T\",\"brewer\":\"B\",\"dose\":15,\"target_water\":200,\"temperature\":93"

int main(void)
{
    recipe_t r;
    assert(!recipe_from_json("{" BASE ",\"grind\":\"Fine\",\"stages\":[{\"type\":\"bloom\",\"target_weight\":40},"
                             "{\"type\":\"wait\",\"duration\":30},{\"type\":\"action\",\"start\":\"at_time\","
                             "\"start_at\":60,\"instructions\":\"Open\"},{\"type\":\"pour\",\"target_weight\":200,"
                             "\"target_flow\":5.5},{\"type\":\"drawdown\",\"duration\":60}]}",
                             &r));
    assert(!recipe_validate(&r));
    assert(r.stage_count == 5 && r.stages[0].type == STAGE_BLOOM && r.stages[2].start == START_AT_TIME);
    assert(r.stages[2].start_at_s == 60 && r.stages[3].target_flow == 5.5f && !strcmp(r.grind, "Fine"));

    // Strict: each of these must be refused, not silently changed.
    assert(strstr(parse("{" BASE ",\"stages\":[{\"type\":\"pour\",\"target_weight\":200}],\"dosee\":1}"), "dosee"));
    assert(strstr(parse("{" BASE ",\"stages\":[{\"type\":\"pour\",\"target_wieght\":200}]}"), "stage 1"));
    assert(parse("{\"name\":\"T\",\"brewer\":\"B\",\"dose\":15,\"target_water\":200,"
                 "\"stages\":[{\"type\":\"pour\",\"target_weight\":200}]}")); // no temperature
    assert(parse("{" BASE ",\"stages\":[{\"type\":\"wait\",\"duration\":-5}]}"));
    assert(parse("{" BASE ",\"stages\":[{\"type\":\"wait\",\"duration\":2.5}]}"));
    assert(parse("{" BASE ",\"stages\":[{\"type\":\"stir\"}]}"));
    assert(parse("{" BASE ",\"stages\":[{\"target_weight\":200}]}")); // no type
    assert(parse("{" BASE ",\"stages\":[]}"));
    assert(parse("{" BASE ",\"dose\":\"15\",\"stages\":[{\"type\":\"pour\",\"target_weight\":200}]}"));
    assert(parse("{\"name\":\"This name is far too long for the field\",\"brewer\":\"B\",\"dose\":15,"
                 "\"target_water\":200,\"temperature\":93,\"stages\":[{\"type\":\"pour\",\"target_weight\":200}]}"));
    assert(strstr(parse("{" BASE ",\"grind\":\"M\xc3\xa9" "dium\",\"stages\":[{\"type\":\"pour\",\"target_weight\":200}]}"), "grind"));
    assert(!parse("{" BASE ",\"prepare\":\"Rinse\",\"source\":\"x\",\"stages\":[{\"type\":\"pour\",\"target_weight\":200}]}"));
    assert(parse("not json") && parse("[1,2]") && parse("{" BASE));
    assert(parse("{" BASE ",\"stages\":[{\"type\":\"pour\",\"target_weight\":150}]}")); // engine: must reach 200

    // Every shipped recipe file parses and validates.
    DIR *d = opendir("assets/recipes");
    assert(d);
    int files = 0;
    for (struct dirent *e; (e = readdir(d));) {
        size_t n = strlen(e->d_name);
        if (n < 6 || strcmp(e->d_name + n - 5, ".json")) continue;
        char path[300], buf[8192];
        snprintf(path, sizeof(path), "assets/recipes/%s", e->d_name);
        FILE *f = fopen(path, "rb");
        assert(f);
        size_t len = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[len] = 0;
        const char *err = parse(buf);
        if (err) printf("%s: %s\n", path, err);
        assert(!err);
        ++files;
    }
    closedir(d);
    assert(files > 0);
    printf("recipe_json_test OK (%d recipe files)\n", files);
    return 0;
}
