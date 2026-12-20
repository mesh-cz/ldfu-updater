// LDFU updater: settings kept by main.cpp that the display menu changes too.
#pragma once
#include <stdint.h>

int8_t app_power();                 // SX1262 output, dBm
void   app_set_power(int8_t dbm);   // kept, applied to the radio and the display, "info" event
