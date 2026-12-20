// LDFU updater: battery and power off.
//
// Battery voltage on the Heltec V4 and V3 as the MeshCore variants read it:
// VBAT divider on GPIO1, switched on by GPIO37 (the active level of the V3
// differs by revision and is read from the pin's pull at the start), 10-bit
// ADC, multiplier 5.42. Boards without it (XIAO) report no battery.
//
// Power off = deep sleep with no wake-up source: Wi-Fi, Bluetooth, radio and
// display off; the RST button (a chip reset) starts the updater again, with
// its firmwares and settings. Low battery (below 3.30 V, steady for 30 s)
// powers off by itself to spare the cell.
#pragma once
#include <stdint.h>

namespace power
{
  void     begin();                 // early in setup(): releases the pins held through a sleep
  void     task();                  // call from loop(): battery samples, low battery
  bool     has_battery();           // this board measures a battery
  uint16_t battery_mv();            // last reading, 0 unknown
  int      battery_pct();           // 0..100, -1 unknown
  [[noreturn]] void off(const char *reason);   // "menu", "command", "battery"
}
