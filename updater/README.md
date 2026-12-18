# updater

Firmware LDFU updater pro desky ESP32-S3 + SX1262. Celý protokol LDFU
(`docs/PROTOCOL.md` v repozitáři LDFU) běží v updateru. Webová stránka
<https://tools.meshcore.cz/ldfu> nebo jiný program jen nahraje firmware a dá
povel k aktualizaci.

| Deska (`<deska>` v názvu souboru) | Rádio | Displej | Flash, místo na firmwary |
|---|---|---|---|
| Heltec V4 (`heltec_v4`) | SX1262 + front end GC1109 / KCT8103L, ~28–30 dBm | OLED, PIN pro Bluetooth náhodný na displeji | 16 MB, LittleFS ~3,4 MB |
| Heltec V3 (`heltec_v3`) | SX1262, 22 dBm | OLED, PIN pro Bluetooth náhodný na displeji | 8 MB, LittleFS ~5,4 MB |
| XIAO ESP32-S3 + Wio-SX1262 (`xiao_s3_wio`) | SX1262, 22 dBm | žádný (OLED SSD1306 na D4/D5 se použije, když je připojený); PIN pro Bluetooth pevný, výchozí **123456** | 8 MB, LittleFS ~5,4 MB |

Zapojení podle variant `heltec_v4`, `heltec_v3` a `xiao_s3_wio` v MeshCore
(`src/board.h`). V3 a XIAO nemají zesilovač: dosah je kratší než u V4.

Stav: ovládání přes USB serial nebo Bluetooth LE, stav na displeji. Heltec V4,
Heltec V3 i XIAO ESP32-S3 + Wio-SX1262 (USB, Bluetooth, displej, aktualizace
firmwaru i bootloaderu rádiem).

## Hotové soubory

Vydání `updater-v<verze>` (Releases) obsahuje:

| Soubor | Kam |
|---|---|
| `ldfu-updater-<deska>-<verze>-merged.bin` | celý obraz na adresu **0x0** |
| `ldfu-updater-<deska>-<verze>-app.bin` | jen aplikace, na 0x10000 |
| `SHA256SUMS.txt` | kontrolní součty |

Mimo tag má verze v názvu i commit (`1.0.0+g5325fbc`). Verze je
`LDFU_UPDATER_VERSION` v `platformio.ini`.

Nahrání bez instalace (Chrome nebo Edge):

1. Otevřít https://espressif.github.io/esptool-js/.
2. **Connect** a vybrat port desky. Když se nepřipojí: držet PRG (XIAO: BOOT),
   krátce stisknout RST, pustit PRG a znovu Connect.
3. Flash Address `0x0`, soubor `…-merged.bin` pro svou desku. **Erase Flash
   nemačkat.** Obraz nesahá na oblast LittleFS, takže firmwary uložené
   v updateru zůstanou.
4. **Program**, pak **Disconnect** a na desce **RST**.

## Build a nahrání

```sh
cd updater
pio run                          # build všech desek
pio run -e heltec_v3 -t upload   # nahrání do jedné desky přes USB (heltec_v4, heltec_v3, xiao_s3_wio)
pio device monitor               # konzole (115200)
```

## Co updater dělá

- Poslouchá beacony repeaterů. Pokud je nastavená jiná frekvence než výchozí
  869,525 MHz, střídá ji s výchozí po 4 s, plus až 4 další frekvence.
- Firmwary (z DFU balíčku `.zip`: obraz `.bin` a init paket `.dat`) ukládá do
  LittleFS, takže přežijí restart. Až 8 slotů, kolik se jich vejde, záleží na
  velikosti (LittleFS má na V4 asi 3,4 MB, na V3 a XIAO 5,4 MB; firmware
  repeateru 480–600 KB). Stejný
  obraz nahraný znovu přepíše svůj slot. Firmware z verze 0.2 se při startu
  přesune do slotu 1.
- Relace s repeaterem: START s tokenem, čekání na mazání, okna po 16 blocích
  240 B s potvrzením, POLL při ztrátě potvrzení, FINISH. Před každým oknem
  krátké LBT. Obnovení přerušené relace, pokud beacon nabízí stejný obraz.
- Výkon SX1262 22 dBm; na V4 front end v režimu plného PA (asi 28–30 dBm).
- Bluetooth LE pod jménem `LDFU-XXXX` (konec MAC adresy): stejné příkazy
  a události jako přes USB. Viz níže.
- Grafický displej (OLED 128×64):
  - po startu na 2 s logo LDFU s verzí (stisk PRG ho přeskočí);
  - stavový řádek: Bluetooth (inverzně = spojeno), USB (minutu po posledním
    příkazu přes USB), frekvence, výkon, počet uložených firmwarů;
  - až 5 slyšených repeaterů: deska (T114, RAK4631, XIAO, YomaMesh…), síla
    signálu sloupečky a v dBm, stáří, značka: ↻ přerušená aktualizace,
    ∅ bez firmwaru, ⚠ YomaMesh, klíč = chce token;
  - při párování PIN;
  - při aktualizaci deska a ID, firmware, procenta velkým písmem, rychlost
    a zbývající čas, fáze 1/3 Mazání – 2/3 Přenos – 3/3 Kontrola, signál oběma
    směry (↓ updater slyší repeater, ↑ repeater slyší updater);
  - výsledek: ✓ HOTOVO / ✗ CHYBA, doba a průměrná rychlost, důvod česky. Po 2 minutách bez aktivity zhasne, rozsvítí ho tlačítko
  PRG (nebo nový repeater, párování, aktualizace). Stiskem PRG zmizí výsledek
  aktualizace. Neúspěšné párování ukáže na 8 s „SELHALO“.

## Bluetooth

- Jedna služba GATT, `bb94e30a-b875-44d0-ada4-d4a6aff70f5a`:
  - RX `bb94e30b-…` (write): příkazy, řádky zakončené `\n`, lze je dělit do
    více zápisů;
  - TX `bb94e30c-…` (notify): odpovědi a události, každý řádek zakončený
    `\n`, rozdělený podle MTU.
- Spojení vyžaduje **spárování s PINem** (6 číslic), zadává se v telefonu
  nebo PC:
  - Heltec V4 a V3: náhodný PIN na displeji, jeden pro celé spojení (pošle ho
    i přes USB jako událost `pin`);
  - XIAO: pevný PIN, výchozí `123456`, změna příkazem `ble pin <6 číslic>`
    (přes USB nebo spárované Bluetooth; webová stránka ho ukáže v nastavení).
  Spárované zařízení se pak připojuje bez PINu.
- Párování začne prohlížeč prvním zápisem příkazu (updater sám o párování
  nežádá, jinak by vedle prohlížeče začal párovat i systém a obojí selhalo).
  Neúspěšné párování spojení neukončí, prohlížeč může zkusit znovu se stejným
  PINem. Stav párování (`ble` se `state` `pairing`, `paired`, `pairing
  failed`) jde do Bluetooth i před spárováním, PIN nikdy. Jinak bez spárování
  updater příkazy ignoruje a nic neposílá; nespárované spojení po 90 s ukončí.
- Najednou jedno spojení Bluetooth. Odpovědi a události jdou do USB
  i Bluetooth zároveň.
- `ble forget` smaže všechna spárovaná zařízení.

## Příkazy (USB serial, 115200, jeden na řádek)

Odpovědi a události jsou JSON, jeden objekt na řádek, typ v poli `ev`.

| Příkaz | Význam | Odpověď |
|---|---|---|
| `info` | stav, nastavení, počet uložených firmwarů a volné místo | `info` |
| `fw` | uložené firmwary | `fw`…, `fw_end` |
| `freq <Hz>` | nastavená frekvence | `info` |
| `extra <Hz,Hz,...>` / `extra none` | další frekvence ke skenování | `info` |
| `power <dBm>` | výkon SX1262, -9 až 22 | `info` |
| `lna on\|off` | LNA při příjmu (jen KCT8103L, V4.3) | `info` |
| `list`, `clear` | slyšené repeatery | `beacon`…, `list_end` |
| `put dat <size>` | začátek nahrávání init paketu (vždy první) | `put` |
| `put bin <size> [název]` | začátek nahrávání obrazu aplikace, název max. 99 znaků | `put` |
| `put bl <size> [název]` | totéž pro LDFU bootloader (max. 40 KiB); repeater musí mít LDFU 1.0.1 nebo novější | `put` |
| `w <offset> <base64>` | data, max. 512 B na řádek | `w` |
| `end <crc32 hex>` | konec nahrávání, kontrola CRC32; po obrazu uloží obojí do slotu | `end` (u obrazu se `slot`) |
| `rm <slot>` | smazat uložený firmware | `fw`…, `fw_end` |
| `flash <id hex> <slot> [token hex]` | aktualizovat repeater slyšený v beaconu firmwarem ze slotu | `progress`…, `done` |
| `abort` | přerušit běžící aktualizaci | `done` |
| `ble` / `ble forget` | stav Bluetooth / smazat spárovaná zařízení | `ble` |
| `ble pin <6 číslic>` | pevný PIN pro párování (jen desky bez displeje, XIAO) | `ble` |

Událost `info`: mj. `ver`, `board` (`heltec_v4`, `heltec_v3`, `xiao_s3_wio`),
`fem` (`GC1109`, `KCT8103L`, `none`), `pin` (pevný PIN, nebo `display`).
Událost `ble`: `name`, `connected`, `bonds`, `pin`.

Událost `fw`: `slot`, `size`, `crc`, `dat` (délka init paketu), `name`,
`type` (`app` aplikace, `bl` bootloader).
`fw_end`: `count`, `slots`, `free` (volné bajty v LittleFS).

Události bez příkazu: `hello` (start, `ver`, `board`), `beacon` (slyšený repeater),
`progress` (fáze `start`, `erase`, `data`, `finish`), `done` (`ok`, `msg`),
`pin` (PIN pro párování Bluetooth), `ble` (`state`: `pairing`, `paired`,
`pairing failed`, `disconnected`), `error` (`msg`).

## Licence

MIT. Používá [RadioLib](https://github.com/jgromes/RadioLib) (MIT),
[NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (Apache-2.0)
a [Adafruit SSD1306](https://github.com/adafruit/Adafruit_SSD1306) + GFX (BSD).
Zapojení rádia, front endu a displeje podle variant `heltec_v4`, `heltec_v3`
a `xiao_s3_wio` v MeshCore.

---

# updater (EN)

LDFU updater firmware for ESP32-S3 + SX1262 boards: **Heltec V4**
(`heltec_v4`, front end ~28-30 dBm), **Heltec V3** (`heltec_v3`, 22 dBm) and
**XIAO ESP32-S3 + Wio-SX1262** (`xiao_s3_wio`, 22 dBm, no display). The whole
LDFU protocol runs in the updater; the web page (or any program) uploads the
firmware and starts the update over USB serial or Bluetooth LE with the
commands above (JSON events, one per line). Bluetooth: one GATT service (RX
write, TX notify, same text lines), pairing with a 6-digit passkey: random and
shown on the OLED of the Heltecs, fixed on the XIAO (default 123456, command
`ble pin`). The browser starts pairing with its first write; a failed pairing
keeps the link for another try. The graphic OLED shows a logo
after the start, a status line (Bluetooth, USB, frequency, power, stored
firmwares), the repeaters heard (board, signal bars, age, marks), the passkey,
the update progress (percent, rate, time left, phase, signal both ways) and the
result. Build with `pio run` (all boards), upload with
`pio run -e <board> -t upload`.
