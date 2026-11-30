#pragma once
#include <stddef.h>

// UTF-8 -> what the ASCII-only ICB fonts can draw: dashes, quotes and Latin accents become their
// plain forms; anything else is dropped (never shown as '?').
void ascii_fold(char *dst, size_t cap, const char *src);
