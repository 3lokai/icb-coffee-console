// cc -std=c11 -Wall -Imain test/battery_test.c main/battery.c -o /tmp/battery_test && /tmp/battery_test
#include <assert.h>
#include <stdio.h>

#include "battery.h"

int main(void)
{
    assert(battery_percent(0) == 0);
    assert(battery_percent(3000) == 0);
    assert(battery_percent(3300) == 18);
    assert(battery_percent(3800) == 80);
    assert(battery_percent(3870) == 90);
    assert(battery_percent(3945) == 100); // a full cell on the plateau, not 85 %
    assert(battery_percent(3957) == 100);
    assert(battery_percent(4200) == 100);
    assert(battery_percent(4400) == 100);
    int last = 0;
    for (int mv = 3000; mv <= 4400; mv += 5) { // monotonic and in range
        int p = battery_percent(mv);
        assert(p >= last && p <= 100);
        last = p;
    }
    puts("battery_test OK");
    return 0;
}
