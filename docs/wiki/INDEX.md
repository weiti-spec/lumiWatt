# LumiWatt Wiki — Index

Stand: 2027-01-01 · Version: `0.1.4`

## Architektur

- `src/core/` — Plattformunabhängige Kernlogik (kein `Arduino.h`, feste Puffer, `enum class` Error-Codes, sprachneutrale i18n-Keys):
  - `hardware.h` — Zentrale Hardware-/Feature-Flags (`LUMIWATT_HW_MODEL`, `LUMIWATT_FLASH_512K`, `LUMIWATT_ENABLE_TLS`, `LUMIWATT_ENABLE_OTA`, `LUMIWATT_FLASH_SIZE_KB`)
  - `crc32.*` — IEEE-802.3-CRC32, SML-1.04-CRC-16/X-25, SHA-256-Hex-Helpers
  - `time_utils.*` — UTC-ISO-8601-Formatierung (`null` bei nicht synchronisierter Uhr) & 15-Minuten-Buckets
  - `provisioning.*` — Gepackter 168-Byte-Block `LUMIWATT_WIFI_V2` (WLAN + DHCP/statische IP)
  - `config.*` — Ping-Pong-Config-Storage (`0x0F7000–0x0F8FFF`), `schemaVersion`-Migration, Startpriorität, Power-Cycle-Reset
  - `history.*` — 24h-Ringpuffer (96 × 15 min) als 2×4-KB-Append-Log (`0x0F9000–0x0FAFFF`)
  - `meter_profiles.*` — Deklarative Zählerprofil-Tabelle (Referenz: `iskra_mt631`)
  - `sml_parser.*` / `d0_parser.*` — Streaming-Parser für SML 1.04 und IEC 62056-21 (D0)
  - `ring_logger.*` — Statischer RAM-Ringpuffer (48 Einträge, 0 Heap-Fragmentierung)
- `src/hal/` — ESP8266-Hardwareadapter (`EspFlashStorage`, `IrPort` inkl. PIN-State-Machine & 5s-Raw-Capture, `WifiManager` inkl. Backup-AP & mDNS/UTC-NTP, `SyslogClient`)
- `src/net/` — `WebServerApp`, `MqttHaClient` (dynamische TLS-Allokation), `OtaManager` (1-/2-Stufen-OTA)
- `src/web/` — Zero-Graphics-SPA (HTML5 `<canvas>`), `i18n/{de,en,fr,es,it}.json`, gebündelt per `scripts/build_web.py`
- `updater/` — Sprachneutrales `lumiwatt-updater.bin` für 2-Stufen-OTA mit Recovery-AP-Fallback
- `tools/` — Lokaler Patcher & Deployer (`wifi-patcher.html`, 5 Sprachen `de, en, fr, es, it`), zero-dependency Helper-Server (`patcher_server.py`, `127.0.0.1` für Web Serial & Tasmota-`/u2`-Proxy) und CLI-Patcher (`patch_wifi.py`)

## 1-MB-Flash-Layout (`ld/lumiwatt_1m.ld` — ESP-01S, ESP-01 1 MB, ESP-01M/ESP8285)

| Bereich | Größe | Zweck |
| :--- | ---: | :--- |
| `0x000000 – 0x000FFF` | 4 KB | eboot Bootloader |
| `0x001000 – 0x0F6FFF` | 984 KB | Firmware & OTA-Staging |
| `0x0F7000 – 0x0F8FFF` | 8 KB | Config-Storage (2× 4 KB Ping-Pong + CRC32) |
| `0x0F9000 – 0x0FAFFF` | 8 KB | 24h-History-Storage (2× 4 KB Append-Log) |
| `0x0FB000 – 0x0FFFFF` | 20 KB | ESP8266 SDK / RF-Kalibrierung |

## 512-KB-Flash-Layout (`ld/lumiwatt_512k.ld` — ESP-01 Classic 512 KB, ohne TLS/OTA)

| Bereich | Größe | Zweck |
| :--- | ---: | :--- |
| `0x000000 – 0x000FFF` | 4 KB | eboot Bootloader |
| `0x001000 – 0x076FFF` | 472 KB | Firmware (Lite-Build ohne BearSSL/TLS & OTA) |
| `0x077000 – 0x078FFF` | 8 KB | Config-Storage (2× 4 KB Ping-Pong + CRC32) |
| `0x079000 – 0x07AFFF` | 8 KB | 24h-History-Storage (2× 4 KB Append-Log) |
| `0x07B000 – 0x07FFFF` | 20 KB | ESP8266 SDK / RF-Kalibrierung |

## PlatformIO-Environments

- Release-Targets (1 MB): `esp01s_{de,en,fr,es,it}` + `esp01s_updater`
- Lokale Targets (ESP-01-Familie): `esp01_1m_{de,en,fr,es,it}` (1 MB), `esp01_512k_{de,en,fr,es,it}` (512 KB Lite), `esp01m_{de,en,fr,es,it}` (ESP8285 1 MB)
- Unit-Tests: `native` (1 MB Defaults), `native_512k` (512 KB Defaults)

## Befehle

```sh
python scripts/check_version.py --mode ci
python scripts/test_version.py
python scripts/test_i18n.py
pio test -e native -e native_512k
pio run -e esp01s_de -e esp01s_en -e esp01s_fr -e esp01s_es -e esp01s_it -e esp01s_updater
pio run -e esp01_1m_de -e esp01_512k_de -e esp01m_de
python scripts/check_sizes.py
python scripts/test_patcher.py
python scripts/export_bins.py --out-dir dist --force
```

## Release-Workflow (`main`-Branch)

- Releases liegen direkt in `main` unter `.release/<version>/` (ältere Versionen bleiben erhalten) plus `.release/latest.json`.
- `scripts/check_version.py` erzwingt bei jeder Firmware-Änderung (`src/`, `updater/`, `ld/`, `platformio.ini`, `scripts/build_web.py`) eine neue, streng höhere SemVer-Version in `platformio.ini`.
- Nach erfolgreichem Build/Test committet `.github/workflows/release.yml` die Binaries nach `main`, erstellt das Tag `vX.Y.Z` und zieht `releases` per Fast-Forward nach (Rückwärtskompatibilität für `v0.1.0`).

## Neues Zählerprofil hinzufügen

1. Neuen Eintrag in `src/core/meter_profiles.cpp` ergänzen (`id`, `nameKey`, Protokoll, Baudrate, Framing, OBIS-Codes, `PinTiming`, `pinHintKey`).
2. `nameKey` (und ggf. `pinHintKey`) in **allen fünf** Sprachdateien `src/web/i18n/{de,en,fr,es,it}.json` ergänzen.
3. `<option>` in `src/web/index.html` hinzufügen und `python scripts/test_i18n.py` sowie `pio test -e native` ausführen.

## Verweise

- [Konzept v3](../concept/conzept_v.3.md)
- [ADR-0001: Projektstandards](../adr/ADR-0001-projektstandards.md)
