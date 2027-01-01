---
type: Architecture
title: "Flash-Layout (1 MB & 512 KB)"
description: Feste Linker-Partitionierung für Firmware, Config-Storage, reservierte Bereiche und SDK-Daten.
resource: ../../../ld/lumiwatt_1m.ld
tags: [architecture, flash, linker, storage, esp8266]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T21:40:00Z }
sources:
  - id: storage-if
    resource: ../../../src/core/storage_interface.h
    title: Flash-Sektoradressen in storage_interface.h
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: check-sizes
    resource: ../../../scripts/check_sizes.py
    title: Flash-Budget-Prüfskript
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Ziel

Durch eine feste Flash-Partitionierung wird bei Updates ausschließlich die Firmware getauscht; die Konfiguration ([Config & Provisioning](/components/config-and-provisioning.md)) bleibt garantiert erhalten.[^concept-v3] Die Adressen sind in `src/core/storage_interface.h` definiert (`FLASH_USER_DATA_END` umfasst ab `v0.2.0` strikt nur die Config-Sektoren).[^storage-if]

## 1-MB-Flash-Layout (`ld/lumiwatt_1m.ld`)

Gilt für **ESP-01S**, **ESP-01 (1 MB)** und **ESP-01M / ESP-01F (ESP8285)** (siehe [ESP-01-Varianten](/hardware/esp01-variants.md)).

| Bereich | Größe | Zweck |
| :--- | ---: | :--- |
| `0x000000 – 0x000FFF` | 4 KB | eboot Bootloader |
| `0x001000 – 0x0F6FFF` | 984 KB | Firmware & OTA-Staging |
| `0x0F7000 – 0x0F8FFF` | 8 KB | Config-Storage (2× 4 KB Ping-Pong + CRC32)[^storage-if] |
| `0x0F9000 – 0x0FAFFF` | 8 KB | Reserviert / ungenutzt (ehemals [History-Storage](/components/history-storage.md), entfernt in `v0.2.0`) |
| `0x0FB000 – 0x0FFFFF` | 20 KB | ESP8266 SDK / RF-Kalibrierung |

## 512-KB-Flash-Layout (`ld/lumiwatt_512k.ld`)

Gilt für **ESP-01 Classic (512 KB, Lite-Build ohne BearSSL/TLS und ohne OTA)**.

| Bereich | Größe | Zweck |
| :--- | ---: | :--- |
| `0x000000 – 0x000FFF` | 4 KB | eboot Bootloader |
| `0x001000 – 0x076FFF` | 472 KB | Firmware (Lite-Build ohne TLS & OTA) |
| `0x077000 – 0x078FFF` | 8 KB | Config-Storage (2× 4 KB Ping-Pong + CRC32)[^storage-if] |
| `0x079000 – 0x07AFFF` | 8 KB | Reserviert / ungenutzt (ehemals [History-Storage](/components/history-storage.md), entfernt in `v0.2.0`) |
| `0x07B000 – 0x07FFFF` | 20 KB | ESP8266 SDK / RF-Kalibrierung |

## Durchgesetzte Größenbudgets

Die automatisierte Prüfung ist als [Flash-Budget-Prüfung (Attested Computation)](/computations/flash-budget-check.md) hinterlegt und erzwingt in `scripts/check_sizes.py`:[^check-sizes]

- Haupt-Firmware (1 MB): max. **600 KB** (`MAX_MAIN_BYTES = 600 * 1024`)[^check-sizes]
- Updater (`esp01s_updater`): max. **440 KB** (`MAX_UPDATER_BYTES = 440 * 1024`)[^check-sizes]
- Kombiniert (`firmware + updater`): max. **984 KB** (`0x001000 – 0x0F6FFF`)[^check-sizes]
- 512-KB-Lite-Build: max. **472 KB** (`0x001000 – 0x076FFF`)[^check-sizes]
- Provisioning-Marker `LUMIWATT_WIFI_V2` muss in jedem Firmware-Binary vorhanden sein.[^check-sizes]

[^storage-if]: Flash-Sektoradressen in storage_interface.h
[^check-sizes]: Flash-Budget-Prüfskript
[^concept-v3]: LumiWatt Konzept v3
