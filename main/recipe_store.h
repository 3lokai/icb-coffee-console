#pragma once
#include "brew.h"

// Every recipe the UI offers: the bundled ones, then ASSET_DIR/recipes/*.json from the SD card.
// A card recipe with the same brewer and name replaces the bundled one. Invalid files are logged
// and skipped, so a bad file can't stop brewing. Call once after the card is mounted.
void recipes_load(void);
int recipes_count(void);
const recipe_t *recipes_get(int i);
