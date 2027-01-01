---
type: Hardware
title: "ESP-01-Varianten & Build-Matrix"
description: Übersicht aller unterstützten ESP-01-Modelle, PlatformIO-Environments und Feature-Flags.
resource: ../../../src/core/hardware.h
tags: [hardware, esp01, esp01s, esp01m, esp8266, esp8285]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: hardware-h
    resource: ../../../src/core/hardware.h
    title: Hardware- und Feature-Flags
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: platformio-ini
    resource: ../../../platformio.ini
    title: PlatformIO Build-Konfiguration
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Unterstützte Modelle

Alle Modelle verwenden die standardmäßige Volkszähler-kompatible UART0-Belegung (`RX = GPIO3`, `TX = GPIO1`, siehe [IR-Lese-Schreib-Kopf](/hardware/ir-read-write-head.md)) und den Flash-Modus **`dout`**.[^concept-v3][^platformio-ini]

| Modell | MCU | Flash | PlatformIO-Envs | Linker-Skript | TLS / OTA | Hinweise |
| :--- | :--- | ---: | :--- | :--- | :--- | :--- |
| **ESP-01S** | ESP8266EX | 1 MB | `esp01s_{de,en,fr,es,it}` + `esp01s_updater` | `ld/lumiwatt_1m.ld` | Voll | Primäres Release-Target; interne Pull-ups, blaue LED auf `GPIO2`[^platformio-ini][^concept-v3] |
| **ESP-01 (1 MB)** | ESP8266EX | 1 MB | `esp01_1m_{de,en,fr,es,it}` | `ld/lumiwatt_1m.ld` | Voll | Schwarzes PCB; lokal gebaut; `dout`-Flash-Modus[^platformio-ini][^concept-v3] |
| **ESP-01 (512 KB)** | ESP8266EX | 512 KB | `esp01_512k_{de,en,fr,es,it}` | `ld/lumiwatt_512k.ld` | Deaktiviert (Lite) | Klassisches blaues PCB; LED teilt `GPIO1` (TX); keine internen 10-kΩ-Pull-ups[^platformio-ini][^concept-v3] |
| **ESP-01M / ESP-01F** | ESP8285 | 1 MB (intern) | `esp01m_{de,en,fr,es,it}` | `ld/lumiwatt_1m.ld` | Voll | Lokal gebaut; zwingend `dout`-Flash-Modus für internen ESP8285-Flash[^platformio-ini][^concept-v3] |

## Compile-Time-Flags

Die Zuordnung erfolgt in `platformio.ini` und `src/core/hardware.h`:[^hardware-h][^platformio-ini]
- `LUMIWATT_HW_MODEL`: `"ESP-01S"`, `"ESP-01-1MB"`, `"ESP-01-512KB"`, `"ESP-01M"`
- `LUMIWATT_FLASH_512K`: `1` nur bei `esp01_512k_*` und `native_512k`
- `LUMIWATT_ENABLE_TLS` / `LUMIWATT_ENABLE_OTA`: Standard `!LUMIWATT_FLASH_512K` (bei 512 KB explizit `0`)

Siehe [Flash-Layout](/architecture/flash-layout.md) für die Speicherbereiche und [Release & Flashen](/playbooks/release-and-flash.md) für `esptool`-Befehle.

[^hardware-h]: Hardware- und Feature-Flags
[^platformio-ini]: PlatformIO Build-Konfiguration
[^concept-v3]: LumiWatt Konzept v3
