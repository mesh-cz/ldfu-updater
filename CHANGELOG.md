# Changelog

Versions of the LDFU updater (`LDFU_UPDATER_VERSION` in `updater/platformio.ini`,
tags `updater-v<version>`).

## 1.1.0 (2026-12-20)

**LDFU bootloader 1.1.0 needs updater 1.1.0 or newer: update the updater
first, then the repeaters' bootloaders.** Updater 1.0.0 does not list
repeaters with bootloader 1.1.0.

- LDFU protocol version 2 with bootloader 1.1.0 and newer: the token never
  goes on the air, START proves it with HMAC-SHA256 over a random number from
  the beacon and carries the SHA-256 of the image. With bootloader 1.0.x the
  updater speaks version 1; the beacon tells which (`proto` in the `beacon`
  event).
- START is repeated for up to 30 s when its answer is lost while the
  repeater erases.
- Its own Wi-Fi network `LDFU-XXXX` (WPA2) with a web page at
  `http://192.168.111.1`, built into the firmware: control from any phone,
  tablet or computer with a browser, no internet needed. Tabs Update,
  Firmware, Settings and Info.
- Connection to a phone hotspot or home Wi-Fi (up to 3 saved networks, mDNS
  `ldfu-xxxx.local`, the page asks for the updater's Wi-Fi password there):
  firmware and bootloaders are downloaded straight from tools.meshcore.cz.
- Updater update without USB (`put ota`, `-app.bin` to the second app
  partition, checked for CRC32, ESP-IDF image and board); from the updater's
  page or from tools.meshcore.cz/ldfu.
- History of the last 30 repeater updates (time, repeater, firmware, result,
  duration, signal); time from the page or NTP.
- "Command for the repeater" card: a random own token and the command
  `start ldfu ota <MHz> <token>` to copy (repeater firmware v1.19.0.04 and
  newer), so a lost answer from the repeater does not matter.
- Display menu with one button (Wi-Fi, QR codes to connect a phone, network,
  power, battery and info, power off); battery voltage on the Heltecs, which
  power off by themselves when the battery is low.

## 1.0.0 (2026-12-18)

First stable release.

- LDFU protocol version 1: beacons, START with the session token, windowed
  DATA with resend, FINISH, resume of an interrupted transfer; firmware and
  bootloader updates over the radio.
- Up to 8 firmwares stored in LittleFS.
- Control over USB serial and Bluetooth LE (passkey pairing; random PIN on the
  Heltec display, fixed PIN on the XIAO).
- Graphic OLED display: repeaters heard, progress, result.
- Boards: Heltec V4, Heltec V3, XIAO ESP32-S3 + Wio-SX1262.
