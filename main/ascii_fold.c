#include "ascii_fold.h"

#include <string.h>

// U+00C0..U+00FF; 0 = drop
static const char latin1[] = "AAAAAAACEEEEIIII" "DNOOOOO\0OUUUUY\0s" "aaaaaaaceeeeiiii" "dnooooo\0ouuuuy\0y";

static const char *fold(unsigned cp)
{
    static char one[2];
    if (cp >= 32 && cp < 127) { one[0] = (char)cp; return one; }
    if (cp >= 0xC0 && cp <= 0xFF) { one[0] = latin1[cp - 0xC0]; return one[0] ? one : ""; }
    switch (cp) {
    case 0xA0: return " ";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2018: case 0x2019: case 0x201B: return "'";
    case 0x201C: case 0x201D: return "\"";
    case 0x2026: return "...";
    case 0xD7: return "x";
    default: return "";
    }
}

void ascii_fold(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    const unsigned char *s = (const unsigned char *)src;
    while (*s && cap) {
        unsigned cp, len = *s < 0x80 ? 1 : (*s >> 5) == 6 ? 2 : (*s >> 4) == 14 ? 3 : (*s >> 3) == 30 ? 4 : 1;
        cp = len == 1 ? *s : *s & (0x7F >> len);
        for (unsigned k = 1; k < len; ++k) {
            if ((s[k] & 0xC0) != 0x80) { len = k; cp = 0; break; } // broken sequence: drop it
            cp = cp << 6 | (s[k] & 0x3F);
        }
        s += len;
        const char *out = fold(cp);
        if (*out == ' ' && (n == 0 || dst[n - 1] == ' ')) continue; // no double or leading spaces
        for (; *out && n + 1 < cap; ++out) dst[n++] = *out;
    }
    while (n && dst[n - 1] == ' ') --n;
    if (cap) dst[n] = 0;
}
