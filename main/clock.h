#pragma once
#include <stdbool.h>

// The board's PCF85063A real-time clock keeps the time while the board has power (USB or
// battery), so the clock is right after a restart without Wi-Fi. NTP corrects it.
void clock_restore(void); // after the display starts (it brings up I2C); sets the time zone
void clock_save(void);    // after an NTP sync
bool clock_valid(void);   // the system time is set (from NTP or the board clock)
