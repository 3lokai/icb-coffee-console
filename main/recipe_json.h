#pragma once
#include "brew.h"

// One recipe from a JSON file (shape: docs/brew-engine.md). Strict: unknown keys, wrong types and
// over-long text are errors, so a typo can't silently change a brew. Returns NULL on success, else
// a short reason. The result still has to pass recipe_validate(). Not thread-safe (static message).
const char *recipe_from_json(const char *text, recipe_t *out);
