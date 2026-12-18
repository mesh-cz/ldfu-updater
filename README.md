# LDFU updater

**CZ** · [EN](#en)

Aktualizace firmwaru nRF52840 repeaterů MeshCore rádiem (SX1262, GFSK) z updateru
v dosahu, bez Bluetooth a bez výstupu k repeateru. Repozitář obsahuje firmware
updateru (složka `updater/`) pro **Heltec V4**, **Heltec V3** a **XIAO ESP32-S3 +
Wio-SX1262** (ESP32-S3 + SX1262): úložiště firmwarů, přenos k repeateru, displej,
samostatný režim pro dron.

**Co je LDFU, jak funguje, specifikace protokolu, přechod z OTAFIX a kompatibilní
verze:** repozitář **LDFU**. Bootloader repeateru: repozitář `ldfu-bootloader`.
Webová stránka pro ovládání updateru: <https://tools.meshcore.cz/ldfu>.

Repeater potřebuje **LDFU bootloader** a firmware s příkazem `start ldfu ota [freq]`.

```
Telefon/PC ── BLE nebo Web Serial ── LDFU updater (Heltec V4/V3, XIAO S3) ── GFSK 869,525 MHz ── repeater (LDFU bootloader)
```

Stav: stabilní verze **1.0.0** (protokol v1, USB serial, Bluetooth LE s PINem, grafický displej) pro Heltec V4, Heltec V3 a XIAO ESP32-S3 + Wio-SX1262.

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
SX1262): firmware storage, transfer to the repeater, display, unattended drone
mode.

**What LDFU is, how it works, the protocol specification, moving from OTAFIX and
compatible versions:** repository **LDFU**. Repeater bootloader: repository
`ldfu-bootloader`. Web page that controls the updater: <https://tools.meshcore.cz/ldfu>.

The repeater needs the **LDFU bootloader** and firmware with the
`start ldfu ota [freq]` command.

Status: stable version **1.0.0** (protocol v1, USB serial, Bluetooth LE with
passkey pairing, graphic display) for the Heltec V4, Heltec V3 and XIAO ESP32-S3 + Wio-SX1262.

License: MIT. Inspired by GDFU (MeshCore Portugal) and drone_meshcore_updater
(recrof); no code from either is included.
