# LDFU updater

[![Ko-fi: Podpořte vývoj · Support](https://img.shields.io/badge/Ko--fi-Podpo%C5%99te%20v%C3%BDvoj%20%C2%B7%20Support-FF5E5B?logo=kofi&logoColor=white)](https://ko-fi.com/wamidev)

**CZ** · [EN](#en)

Aktualizace firmwaru nRF52840 repeaterů MeshCore rádiem (SX1262, GFSK) z updateru
v dosahu, bez Bluetooth a bez výstupu k repeateru. Repozitář obsahuje firmware
updateru (složka `updater/`) pro **Heltec V4**, **Heltec V3** a **XIAO ESP32-S3 +
Wio-SX1262** (ESP32-S3 + SX1262): úložiště firmwarů, přenos k repeateru, displej,
vlastní webová stránka přes Wi-Fi.

**Co je LDFU, jak funguje, specifikace protokolu, přechod z OTAFIX a kompatibilní
verze:** repozitář **LDFU**. Bootloader repeateru: repozitář `ldfu-bootloader`.
Webová stránka pro ovládání updateru: <https://www.ldfu.eu/tool/> nebo <https://tools.meshcore.cz/ldfu> (USB, Bluetooth)
nebo stránka v updateru: přes jeho Wi-Fi `LDFU-XXXX` na <http://192.168.111.1>, přes hotspot
telefonu nebo domácí Wi-Fi na `http://ldfu-xxxx.local` (`xxxx` = konec jména sítě updateru) nebo
na IP adrese z displeje (Android `.local` často nenajde).

Repeater potřebuje **LDFU bootloader** a firmware s příkazem `start ldfu ota [freq]`
(od firmwaru v1.19.0.04 i s vlastním tokenem: `start ldfu ota [freq] [token]`).

```
Telefon/PC ── BLE, Web Serial nebo Wi-Fi ── LDFU updater (Heltec V4/V3, XIAO S3) ── GFSK 869,525 MHz ── repeater (LDFU bootloader)
```

Stav: stabilní verze **1.2.2** (protokol v2 s bootloaderem LDFU 1.1.0, v1 s 1.0.x; USB serial,
Bluetooth LE s PINem, vlastní Wi-Fi stránka, připojení k hotspotu nebo domácí Wi-Fi, aktualizace
updateru bez USB, historie aktualizací, grafický displej s menu; od 1.2.0 displej i stránka
anglicky, česky, slovensky, německy a polsky, zdroj firmwaru www.ldfu.eu nebo tools.meshcore.cz,
tokeny repeaterů uložené v updateru, nahrazení uložených souborů novějšími a odhad doby aktualizace;
od 1.2.2 upozornění na nový updater a dotaz před výměnou zkopírovaného tokenu).

**Bootloader LDFU 1.1.0 vyžaduje updater 1.1.0:** nejdřív aktualizujte updater, pak bootloadery
repeaterů. Updater 1.0.0 repeatery s bootloaderem 1.1.0 v seznamu vůbec neuvidí.

| Repeatery v dosahu | Aktualizace firmwaru repeateru |
|---|---|
| ![Repeatery v dosahu](updater/docs/display/02-repeaters.png) | ![Aktualizace firmwaru repeateru](updater/docs/display/04-transfer.png) |

Další obrazovky (menu, připojení telefonu, Bluetooth):
[updater/README.md](updater/README.md#obrazovky-displeje-heltec-v4).

## Hotové soubory updateru

Vydání `updater-v<verze>` (Releases), viz [updater/README.md](updater/README.md#hotové-soubory).

## Výchozí rádio

| Parametr | Hodnota |
|---|---|
| Frekvence | 869,525 MHz (mezi MeshCore CZ 869,432 a EU 869,618), lze změnit |
| Modulace | GFSK 50 kbps, deviace 12,5 kHz, BT 0,5, RX šířka 117,3 kHz |
| Výkon updateru | SX1262 22 dBm (Heltec V4 přes zesilovač ~28–30 dBm), krátké LBT před každým oknem paketů |

## Podpořte vývoj

Pokud vám LDFU ušetřilo cestu k repeateru a chcete podpořit další vývoj, můžete
přispět na [Ko-fi](https://ko-fi.com/wamidev). Děkujeme!

## Licence

MIT, viz [LICENSE](LICENSE). Inspirováno projekty
[GDFU](https://github.com/jbrazio/gdfu) (MeshCore Portugal) a
[drone_meshcore_updater](https://github.com/recrof/drone_meshcore_updater) (recrof);
kód z nich v tomto repozitáři není.

---

## EN

Updates the firmware of nRF52840 MeshCore repeaters over the radio (SX1262,
GFSK) from an updater within range, with no Bluetooth and no climb to the
repeater. This repository holds the updater firmware (folder `updater/`) for the
**Heltec V4**, **Heltec V3** and **XIAO ESP32-S3 + Wio-SX1262** (ESP32-S3 +
SX1262): firmware storage, transfer to the repeater, display, its own web page
over Wi-Fi.

**What LDFU is, how it works, the protocol specification, moving from OTAFIX and
compatible versions:** repository **LDFU**. Repeater bootloader: repository
`ldfu-bootloader`. Web page that controls the updater: <https://www.ldfu.eu/tool/> or <https://tools.meshcore.cz/ldfu> (USB, Bluetooth)
or the page in the updater: over its Wi-Fi `LDFU-XXXX` at <http://192.168.111.1>, over a phone
hotspot or home Wi-Fi at `http://ldfu-xxxx.local` (`xxxx` = the end of the updater's network name)
or at the IP address on the display (Android often does not resolve `.local`).

The repeater needs the **LDFU bootloader** and firmware with the
`start ldfu ota [freq]` command (from firmware v1.19.0.04 also with an own token:
`start ldfu ota [freq] [token]`).

```
Phone/PC ── BLE, Web Serial or Wi-Fi ── LDFU updater (Heltec V4/V3, XIAO S3) ── GFSK 869.525 MHz ── repeater (LDFU bootloader)
```

Status: stable version **1.2.2** (protocol v2 with LDFU bootloader 1.1.0, v1 with 1.0.x;
USB serial, Bluetooth LE with passkey pairing, its own Wi-Fi page, phone hotspot or home
Wi-Fi, updater update without USB, update history, graphic display with a menu; since 1.2.0
the display and the page in English, Czech, Slovak, German and Polish, firmware source
www.ldfu.eu or tools.meshcore.cz, repeater tokens kept in the updater, replacing stored files
with newer versions and an estimate of the update duration; since 1.2.2 a notice of a newer
updater and a question before a copied token is replaced).

**LDFU bootloader 1.1.0 needs updater 1.1.0:** update the updater first, then the
repeaters' bootloaders. Updater 1.0.0 does not list repeaters with bootloader 1.1.0 at all.

| Repeaters in range | Firmware update of a repeater |
|---|---|
| ![Repeaters in range](updater/docs/display/en/02-repeaters.png) | ![Firmware update of a repeater](updater/docs/display/en/04-transfer.png) |

More screens (menu, connecting a phone, Bluetooth):
[updater/README.md](updater/README.md#display-screens-heltec-v4).

### Ready-made updater files

The `updater-v<version>` releases (Releases), see [updater/README.md](updater/README.md#updater-en).

### Default radio

| Parameter | Value |
|---|---|
| Frequency | 869.525 MHz (between MeshCore CZ 869.432 and EU 869.618), can be changed |
| Modulation | GFSK 50 kbps, deviation 12.5 kHz, BT 0.5, RX bandwidth 117.3 kHz |
| Updater power | SX1262 22 dBm (Heltec V4 through the amplifier ~28–30 dBm), a short LBT before every window of packets |

### Support development

If LDFU saved you a trip to a repeater and you want to support further development,
you can chip in on [Ko-fi](https://ko-fi.com/wamidev). Thank you!

### License

MIT, see [LICENSE](LICENSE). Inspired by
[GDFU](https://github.com/jbrazio/gdfu) (MeshCore Portugal) and
[drone_meshcore_updater](https://github.com/recrof/drone_meshcore_updater) (recrof);
no code from either is included in this repository.
