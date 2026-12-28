# Changelog

Versions of the LDFU updater (`LDFU_UPDATER_VERSION` in `updater/platformio.ini`,
tags `updater-v<version>`).

## 1.2.2 (2026-12-28)

Stable version, the same code as 1.2.2rc.2 (tested on hardware). Only the
updater's web page changes; the radio protocol, the display and the settings
stay as in 1.2.1.

- A newer updater is hard to miss: when the page is opened through home Wi-Fi
  or a hotspot and the firmware source (www.ldfu.eu or tools.meshcore.cz) has a
  newer stable updater, an arrow ↑ shows on the **Settings** tab, a short
  notice at the top of the **Update** tab has **Show** (jumps to the card), and
  the **Updater update** card is outlined in blue with **Download and flash**
  as the main button. On the updater's own Wi-Fi (no internet) nothing changes.
  The page lives in the updater, so the notice works from 1.2.2 on; 1.2.1 and
  older show only the line in Settings.
- **New token** on the "Command for the repeater" card asks first when the
  token shown has already been copied (valid 24 h): a repeater the command was
  sent to may wait for exactly that token, so a stray click no longer replaces
  it. A token not copied yet is replaced at once.

## 1.2.2rc.2 (2026-12-28)

Test version. Only the updater's web page changes; the radio protocol, the
display and the settings stay as in 1.2.1.

- **New token** on the "Command for the repeater" card asks first when the
  token shown has already been copied (valid 24 h): a repeater the command
  was sent to may wait for exactly that token, so a stray click no longer
  replaces it. A token not copied yet is replaced at once, as before.
- Includes 1.2.2rc.1: an arrow ↑ on the **Settings** tab, a notice on the
  **Update** tab and the outlined **Updater update** card when a newer stable
  updater is on the firmware source.

## 1.2.2rc.1 (2026-12-23)

Test version. Only the updater's web page changes; the radio protocol, the
display and the settings stay as in 1.2.1.

- A newer updater on the firmware source (www.ldfu.eu or tools.meshcore.cz,
  page opened through home Wi-Fi or a hotspot) is now hard to miss: an arrow
  ↑ on the **Settings** tab, a short notice at the top of the **Update** tab
  with **Show**, which jumps to the card, and the **Updater update** card
  outlined in blue with **Download and flash** as the main button. Only stable
  versions newer than the running one count; on the updater's own Wi-Fi
  (no internet) nothing changes.
- The notice appears from this version on: the page lives in the updater, so
  1.2.1 and older still show only the line in Settings.

## 1.2.1 (2026-12-23)

Only the updater's web page changes; the radio protocol, the display and the
settings stay as in 1.2.0.

- Firmware source `ldfu`: the page downloads from **www.ldfu.eu**, the
  website's main address (1.2.0 used ldfu.eu). When www.ldfu.eu cannot be
  reached it uses a backup address of the same website, also for a single
  file whose download breaks off; the size and SHA-256 check against the list
  stays.
- Help link (Info tab): opens the guides in the page's language (Czech
  `/cz/`, Slovak, German, Polish, else English) and works even before
  www.ldfu.eu answers. In 1.2.0 it pointed to ldfu.eu/docs/.
- Settings → Firmware source names www.ldfu.eu.

## 1.2.0 (2026-12-23)

The radio protocol stays: updater 1.2.0 works with LDFU bootloader 1.1.0
(protocol version 2) and 1.0.x (version 1).

- Languages: the display and the updater's web page in English, Czech,
  Slovak, German or Polish, one setting kept in the updater (display menu
  **Language**, the language list at the top of the page, command `lang`). A
  new updater starts in English and asks for the language at its first
  start; an updater updated from 1.1.x keeps Czech.
- Firmware source `site ldfu|cz`, kept in the updater: where the updater's
  page downloads repeater firmware, the LDFU bootloader and a new updater
  version from, and which web it links to. `ldfu` = ldfu.eu (MeshCore + LDFU;
  a backup address when ldfu.eu cannot be reached), `cz` = tools.meshcore.cz
  (MeshCore Czech). A new updater starts with `ldfu`, one updated from 1.1.x
  keeps `cz`, the web that flashes the updater sets its own. **Settings →
  Firmware source** on the page.
- Tokens kept in the updater: **Keep the token in the updater for this
  repeater** on the repeater card; the updater uses it whenever the repeater
  asks for a token and none was given, from any page or device. The token of
  **Command for the repeater** is kept for any repeater for 24 hours. Tokens
  never leave the updater; the page lists only whom they are for
  (**Settings → Tokens in the updater**, command `token`).
- Newer versions of stored files: through another network the page compares
  the stored repeater firmware and LDFU bootloaders with the chosen web and
  offers **Replace with newer** (download, size and SHA-256 check, store,
  then the old file is deleted).
- Estimate of the update duration on the repeater card and in the
  confirmation: from the last successful updates in the history, else from
  the protocol; longer with a weak signal.
- History as CSV (Info → Download CSV).
- "Command for the repeater": the copied token stays in the browser until an
  update with it succeeds, at most 24 hours (was 30 minutes).
- The logo says "Radio DFU"; the display (Battery and info) and the page's
  Info tab show the project link github.com/mesh-cz.
- Fixes: the display did not translate the result "Wrong file: use the
  -app.bin"; shorter result texts that did not fit the screen.
- The display texts are in one table (`src/texts.h`); the build checks that
  every text fits its place on the screen, is plain ASCII and has the same
  `%` formats in every language.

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
