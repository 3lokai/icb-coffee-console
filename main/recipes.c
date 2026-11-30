#include "brew.h"

// Bundled starter recipes. Plain data: they pass through recipe_validate like any other.
// Weights are cumulative water from brew start.

#define POUR(g, flow, text) {.type = STAGE_POUR, .target_weight = g, .target_flow = flow, .instructions = text}
#define BLOOM(g, text) {.type = STAGE_BLOOM, .target_weight = g, .target_flow = 4, .instructions = text}
#define WAIT(s, text) {.type = STAGE_WAIT, .duration_s = s, .instructions = text}
#define DRAWDOWN(s, text) {.type = STAGE_DRAWDOWN, .duration_s = s, .instructions = text}
#define ACTION(text) {.type = STAGE_ACTION, .instructions = text}

const recipe_t bundled_recipes[] = {
    {
        .name = "Switch hybrid", .brewer = "Hario Switch",
        .dose = 15, .target_water = 240, .temperature = 93, .grind = "Medium-fine",
        .stage_count = 6,
        .stages = {
            ACTION("Close the Switch"),
            BLOOM(50, "Bloom: wet all the grounds"),
            WAIT(30, "Let it bloom"),
            POUR(240, 6, "Pour to 240 g"),
            {.type = STAGE_ACTION, .start = START_AT_TIME, .start_at_s = 120, .instructions = "Open the Switch"},
            DRAWDOWN(60, "Let it drain"),
        },
    },
    {
        .name = "Two-pour", .brewer = "Hario Neo",
        .dose = 15, .target_water = 250, .temperature = 93, .grind = "Medium-fine",
        .stage_count = 6,
        .stages = {
            BLOOM(45, "Bloom: wet all the grounds"),
            WAIT(35, "Let it bloom"),
            POUR(150, 5, "Pour in slow circles to 150 g"),
            WAIT(10, "Let it settle"),
            POUR(250, 5, "Pour in slow circles to 250 g"),
            DRAWDOWN(60, "Let it drain"),
        },
    },
    {
        .name = "Standard", .brewer = "AeroPress",
        .dose = 15, .target_water = 220, .temperature = 90, .grind = "Medium-fine",
        .stage_count = 4,
        .stages = {
            POUR(220, 8, "Pour all the water"),
            ACTION("Stir 3 times, fit the plunger"),
            WAIT(75, "Steep"),
            DRAWDOWN(30, "Press gently until it hisses"),
        },
    },
    {
        .name = "Closed bloom", .brewer = "Pulsar Mini",
        .dose = 12, .target_water = 200, .temperature = 95, .grind = "Medium",
        .stage_count = 6,
        .stages = {
            ACTION("Close the valve"),
            BLOOM(40, "Bloom: wet all the grounds"),
            WAIT(40, "Let it bloom"),
            ACTION("Open the valve"),
            POUR(200, 3, "Pour slowly in the centre to 200 g"),
            DRAWDOWN(90, "Let it drain"),
        },
    },
    {
        .name = "Classic immersion", .brewer = "French Press",
        .dose = 15, .target_water = 250, .temperature = 93, .grind = "Medium-coarse",
        .stage_count = 4,
        .stages = {
            POUR(250, 7, "Pour all the water"),
            WAIT(240, "Let the coffee steep"),
            ACTION("Break the crust and skim"),
            DRAWDOWN(60, "Press gently and serve"),
        },
    },
};
const int bundled_recipe_count = sizeof(bundled_recipes) / sizeof(bundled_recipes[0]);
