---
type: Component
title: "Konfiguration & Provisioning"
description: Ausfallsicherer Ping-Pong-Config-Store, Power-Cycle-Reset und LUMIWATT_WIFI_V2 Provisioning-Block.
resource: ../../../src/core/config.h
tags: [component, config, provisioning, flash, wifi, reset]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T21:55:00Z }
sources:
  - id: config-h
    resource: ../../../src/core/config.h
    title: ConfigStore und ConfigData Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: provisioning-h
    resource: ../../../src/core/provisioning.h
    title: ProvisioningBlock Header (LUMIWATT_WIFI_V2)
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# ConfigStore (Ping-Pong + CRC32)

`ConfigStore` speichert `ConfigData` in zwei alternierenden 4-KB-Sektoren (siehe [Flash-Layout](/architecture/flash-layout.md)) mit `CONFIG_MAGIC = 0x4C574346` (`"LWCF"`), `CONFIG_SCHEMA_VERSION = 2` (automatische Migration von `v1`), fortlaufender `revision` und IEEE-802.3-CRC32.[^config-h] Ein `static_assert` garantiert, dass `ConfigRecord` in einen 4-KB-Sektor passt.[^config-h]

- **Web-UI-PIN-Schutz (Schema v2):** Optionale PIN-Sperre für die Weboberfläche (`webPinEnabled`, Standard `0` / aus; `webPin`, Standard `"123456"`, 4–12 Ziffern). Im Gegensatz zur reinen RAM-Zähler-PIN (IR) wird die Web-PIN persistent gespeichert, aber **niemals** im Klartext über `GET /api/config` ausgeliefert (`webPinIsDefault`).[^config-h]
- **Power-Cycle-Notreset:** `POWER_CYCLE_RESET_THRESHOLD = 5` setzt bei 5 kurz aufeinanderfolgenden Neustarts das Heim-WLAN **und** die Web-UI-PIN-Abfrage (`webPinEnabled = 0`) zurück und startet den Backup-AP.[^config-h]
- **Factory-Reset-Marker:** `factoryReset` verhindert nach einem expliziten Reset den erneuten Import des eingebetteten Provisioning-Blocks.[^config-h][^concept-v3]
- **OTA-Handoff:** Enthält `otaMode`, `otaTargetLang`, `otaManifestUrl`, `otaBaseUrl`, `otaPending`, `otaPendingPath`, `otaPendingSha256`, `otaPendingSize` für [OTA & Release](/architecture/ota-and-release.md).[^config-h]

# ProvisioningBlock (`LUMIWATT_WIFI_V2`)

Der gepackte Block ermöglicht das lokale Einbetten von WLAN-Daten in die `.bin`-Datei über die [WLAN-Patcher-Tools](/components/wifi-patcher-tooling.md).[^provisioning-h]

- **Größe:** exakt **168 Bytes** (`static_assert`)[^provisioning-h]
- **Magic:** `"LUMIWATT_WIFI_V2"`[^provisioning-h]
- **Felder:** `ssid[33]`, `password[65]`, `deviceName[33]`, `wifiStaticIp`, `ip[4]`, `gateway[4]`, `subnet[4]`, `dns[4]`, `crc32`.[^provisioning-h]

> **Abweichung zur Rohquelle (`conzept_v.3.md`):** Das ursprüngliche Konzept beschrieb noch `LUMIWATT_WIFI_V1` ohne statische IPv4-Felder.[^concept-v3] Seit Commit `7eb41da` (und aktuell in `0.1.3`) ist `LUMIWATT_WIFI_V2` mit DHCP-/Static-IP-Unterstützung implementiert.[^provisioning-h]

# Start-Priorität

1. Gültige Konfiguration im Config-Storage vorhanden → immer diese verwenden (OTA-sicher).[^concept-v3]
2. Jungfräulicher Flash + gültiger `LUMIWATT_WIFI_V2`-Block → einmalig importieren und verbinden (Timeout 60 s → Fallback-AP).[^concept-v3][^provisioning-h]
3. `factoryReset == 1` → direkt im Backup-Konfigurations-AP starten.[^concept-v3]

[^config-h]: ConfigStore und ConfigData Header
[^provisioning-h]: ProvisioningBlock Header (LUMIWATT_WIFI_V2)
[^concept-v3]: LumiWatt Konzept v3
