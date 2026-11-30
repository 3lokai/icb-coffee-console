#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ascii_fold.h"

static void check(const char *in, const char *want)
{
    char out[64];
    ascii_fold(out, sizeof(out), in);
    if (strcmp(out, want)) { printf("ascii_fold(\"%s\") = \"%s\", want \"%s\"\n", in, out, want); assert(0); }
}

int main(void)
{
    check("Ethiopia \xe2\x80\x93 Guji", "Ethiopia - Guji");
    check("Caf\xc3\xa9 \xe2\x80\x9cNatural\xe2\x80\x9d", "Cafe \"Natural\"");
    check("Ethiopia \xe1\x8a\xa0\xe1\x8b\xb2\xe1\x88\xb5 Guji", "Ethiopia Guji"); // Ge'ez dropped, one space left
    check("Bean \xf0\x9f\x98\x80", "Bean");                                     // emoji dropped
    check("bad \xc3 tail", "bad tail");                                         // broken UTF-8
    char small[5];
    ascii_fold(small, sizeof(small), "abcdefgh");
    assert(!strcmp(small, "abcd"));
    puts("ascii_fold ok");
    return 0;
}
