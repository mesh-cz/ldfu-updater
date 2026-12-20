# LDFU updater

**CZ** · [EN](#en)

Aktualizace firmwaru nRF52840 repeaterů MeshCore rádiem (SX1262, GFSK) z updateru
v dosahu, bez Bluetooth a bez výstupu k repeateru. Repozitář obsahuje firmware
updateru (složka `updater/`) pro **Heltec V4**, **Heltec V3** a **XIAO ESP32-S3 +
Wio-SX1262** (ESP32-S3 + SX1262): úložiště firmwarů, přenos k repeateru, displej,
vlastní webová stránka přes Wi-Fi.

**Co je LDFU, jak funguje, specifikace protokolu, přechod z OTAFIX a kompatibilní
verze:** repozitář **LDFU**. Bootloader repeateru: repozitář `ldfu-bootloader`.
Webová stránka pro ovládání updateru: <https://tools.meshcore.cz/ldfu> (USB, Bluetooth)
nebo stránka v updateru přes jeho Wi-Fi `LDFU-XXXX` (<http://192.168.111.1>).

Repeater potřebuje **LDFU bootloader** a firmware s příkazem `start ldfu ota [freq]`
(od firmwaru v1.19.0.04 i s vlastním tokenem: `start ldfu ota [freq] [token]`).

```
Telefon/PC ── BLE, Web Serial nebo Wi-Fi ── LDFU updater (Heltec V4/V3, XIAO S3) ── GFSK 869,525 MHz ── repeater (LDFU bootloader)
```

Stav: stabilní verze **1.1.0** (protokol v2 s bootloaderem LDFU 1.1.0, v1 s 1.0.x; USB serial,
Bluetooth LE s PINem, vlastní Wi-Fi stránka, připojení k hotspotu nebo domácí Wi-Fi, aktualizace
updateru bez USB, historie aktualizací, grafický displej s menu).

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
`ldfu-bootloader`. Web page that controls the updater: <https://tools.meshcore.cz/ldfu> (USB, Bluetooth)
or the page in the updater over its Wi-Fi `LDFU-XXXX` (<http://192.168.111.1>).

The repeater needs the **LDFU bootloader** and firmware with the
`start ldfu ota [freq]` command (from firmware v1.19.0.04 also with an own token:
`start ldfu ota [freq] [token]`).

Status: stable version **1.1.0** (protocol v2 with LDFU bootloader 1.1.0, v1 with 1.0.x;
USB serial, Bluetooth LE with passkey pairing, its own Wi-Fi page, phone hotspot or home
Wi-Fi, updater update without USB, update history, graphic display with a menu) for the
Heltec V4, Heltec V3 and XIAO ESP32-S3 + Wio-SX1262.

**LDFU bootloader 1.1.0 needs updater 1.1.0:** update the updater first, then the
repeaters' bootloaders. Updater 1.0.0 does not list repeaters with bootloader 1.1.0 at all.

| Repeaters in range | Firmware update of a repeater |
|---|---|
| ![Repeaters in range](updater/docs/display/02-repeaters.png) | ![Firmware update of a repeater](updater/docs/display/04-transfer.png) |

More screens (menu, connecting a phone, Bluetooth):
[updater/README.md](updater/README.md#display-screens-heltec-v4).

License: MIT. Inspired by GDFU (MeshCore Portugal) and drone_meshcore_updater
(recrof); no code from either is included.
