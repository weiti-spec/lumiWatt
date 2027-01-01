---
type: Architecture
title: Schichtenarchitektur
description: Modulare Trennung von plattformunabhängiger Kernlogik, ESP8266-HAL, Netzwerk, Web-UI, Updater und Werkzeugen.
resource: ../../../src/main.cpp
tags: [architecture, core, hal, net, web, updater]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
  - id: hardware-h
    resource: ../../../src/core/hardware.h
    title: Hardware- und Feature-Flags
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: error-codes-h
    resource: ../../../src/core/error_codes.h
    title: Sprachneutrale ErrorCode-Definitionen
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: platformio-ini
    resource: ../../../platformio.ini
    title: PlatformIO Build-Konfiguration
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# Schichtenübersicht

Die Firmware trennt Hardware-unabhängige Logik strikt von ESP8266-spezifischen Adaptern, damit Kernmodule direkt auf dem PC mit nativen Unit-Tests (`native`, `native_512k`) geprüft werden können.[^concept-v3][^platformio-ini]

| Schicht / Pfad | Verantwortung | Abhängigkeiten & Regeln |
| :--- | :--- | :--- |
| `src/core/` | Hardware-Flags, CRC/SHA-Helper, UTC-Zeitfunktionen, Provisioning, Config-Store, 24h-History, SML-/D0-Parser, Zählerprofile, RingLogger | Kein `Arduino.h`, feste Puffer, `enum class ErrorCode` mit sprachneutralen Keys (`errorKey()`)[^error-codes-h] |
| `src/hal/` | `EspFlashStorage`, `IrPort` (UART, PIN-Blinker, Raw-Capture), `WifiManager` (STA, Backup-AP, mDNS, UTC-NTP), `SyslogClient` | Kapselt ESP8266-Hardware-APIs; beachtet [IR-Lese-Schreib-Kopf](/hardware/ir-read-write-head.md) |
| `src/net/` | `WebServerApp`, `MqttHaClient` (dynamisches BearSSL-TLS), `OtaManager` | Nutzt `src/core/` und `src/hal/`; Details in [Web-UI & API](/components/web-ui-and-api.md), [MQTT & HA](/components/mqtt-and-home-assistant.md) und [OTA & Release](/architecture/ota-and-release.md) |
| `src/web/` | Statische Zero-Graphics-SPA (`index.html`, `app.js`, `app.css`) und 5 Sprachdateien (`i18n/{de,en,fr,es,it}.json`) | Per `scripts/build_web.py` gzip-komprimiert in `web_assets.h` eingebettet |
| `updater/` | Sprachneutrales `lumiwatt-updater.bin` für 2-Stufen-OTA | Wiederverwendet gezielt `core/crc32.cpp`, `core/config.cpp`, `core/time_utils.cpp`, `hal/flash_storage.cpp`[^platformio-ini] |
| `tools/` | Lokale Werkzeuge (`wifi-patcher.html`, `patcher_server.py`, `patch_wifi.py`) | Siehe [WLAN-Patcher-Tools](/components/wifi-patcher-tooling.md) |
| `test/` | Native Unit-Tests (`test/test_core/test_main.cpp`) | Läuft in `native` (1 MB) und `native_512k` (512 KB)[^platformio-ini] |

## Zentrale Feature-Flags

`src/core/hardware.h` steuert die Build-Varianten über Compile-Time-Flags (`LUMIWATT_HW_MODEL`, `LUMIWATT_FLASH_512K`, `LUMIWATT_ENABLE_TLS`, `LUMIWATT_ENABLE_OTA`, `LUMIWATT_FLASH_SIZE_KB`).[^hardware-h] Auf 512-KB-Builds sind TLS und OTA automatisch deaktiviert (siehe [ESP-01-Varianten](/hardware/esp01-variants.md)).[^hardware-h]

[^concept-v3]: LumiWatt Konzept v3
[^hardware-h]: Hardware- und Feature-Flags
[^error-codes-h]: Sprachneutrale ErrorCode-Definitionen
[^platformio-ini]: PlatformIO Build-Konfiguration
