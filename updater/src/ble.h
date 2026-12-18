// LDFU updater: Bluetooth LE link for the web page (Web Bluetooth).
//
// One GATT service carries the same text lines as the USB serial port:
// commands are written to RX, answers and events come as notifications on
// TX, split to the link MTU, each line ending with '\n'. The link needs
// pairing with a 6-digit passkey: on boards with a display a random one per
// link, shown there (and printed on USB as a "pin" event); on boards without
// one a fixed passkey (default 123456, command `ble pin`). Bonded devices
// reconnect without it. The browser starts pairing with its first write; a
// failed pairing keeps the link for another try. Pairing state events go to
// the link already before pairing ends ({"ev":"ble","state":"pairing"}, ...).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define LDFU_BLE_SERVICE_UUID "bb94e30a-b875-44d0-ada4-d4a6aff70f5a"
#define LDFU_BLE_RX_UUID      "bb94e30b-b875-44d0-ada4-d4a6aff70f5a"   // write: commands
#define LDFU_BLE_TX_UUID      "bb94e30c-b875-44d0-ada4-d4a6aff70f5a"   // notify: answers, events

namespace ble
{
  void        begin(uint32_t fixed_pin);   // 0: random passkey per link (display)
  void        task();                 // call from loop(): pairing timeout, events
  const char *name();                 // advertised name, LDFU-XXXX
  bool        connected();            // a paired device is connected
  int         read();                 // next byte written by the device, -1 if none
  void        send_line(const char *line);
  bool        pairing(uint32_t *pin); // pairing running: the passkey to show
  uint32_t    pairing_failed_ms();    // millis() of the last failed pairing (of the last link), 0 if none
  uint32_t    fixed_pin();            // the fixed passkey, 0 on boards with a display
  void        set_fixed_pin(uint32_t pin);
  void        forget();               // delete all bonds
  int         bonds();
}
