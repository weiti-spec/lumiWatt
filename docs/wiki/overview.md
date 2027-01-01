---
type: Overview
title: LumiWatt Projektüberblick
description: Schlanke Open-Source-Firmware für IR-Stromzähler-Leseköpfe auf Basis der ESP-01-Familie.
tags: [overview, esp8266, esp01, smart-meter, sml]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T22:25:00Z }
sources:
  - id: concept-v3
    resource: ../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
  - id: adr-0001
    resource: ../raw/adr/ADR-0001-projektstandards.md
    title: "ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards"
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
  - id: platformio-ini
    resource: ../../platformio.ini
    title: PlatformIO Build-Konfiguration
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: latest-json
    resource: ../../.release/latest.json
    title: Aktuelles Release-Manifest
    author: process:release-workflow
    last_modified: 2026-12-31T20:07:30Z
---

# Überblick

**LumiWatt** ist eine spezialisierte Open-Source-Firmware für elektronische Stromzähler (mMe) auf Basis der **ESP-01-Familie** (primäres Release-Ziel: ESP-01S mit 1 MB Flash).[^concept-v3] Sie ersetzt manuelle Tasmota-SML-Skripte durch eine schnelle, reine Live-Weboberfläche ohne Verlaufsdiagramme (Standard-Aktualisierung **1 s**), optionalen Web-UI-PIN-Schutz (Standard `123456`, aus), konfigurierbare MQTT-Sendeintervalle (Standard **2 s**) sowie Home-Assistant-Integration per 1-Klick-Verbindung, YAML-Editor und MQTT Auto-Discovery.[^concept-v3]

## Aktueller Stand

| Eigenschaft | Wert |
| :--- | :--- |
| **Firmware-Version (`platformio.ini`)** | `0.2.1`[^platformio-ini] |
| **Letztes veröffentlichtes Release (`.release/latest.json`)** | `0.2.0` (`2027-01-01T22:21:32Z`)[^latest-json] |
| **Verbindliche Standards** | [ADR-0001: Projektstandards](/decisions/adr-0001-project-standards.md)[^adr-0001] |
| **Sprachen (1 Build pro Sprache)** | `de`, `en` (Fallback), `fr`, `es`, `it`[^adr-0001] |

> **Hinweis:** Zwischen `platformio.ini` (`0.2.1`) und `.release/latest.json` (`0.2.0`) liegt die noch nicht in `.release/` veröffentlichte Versionsstufe `0.2.1`, die `v0.2.0` (Web-UI-PIN-Schutz, Live-Dashboard ohne 24h-Verlauf, Home-Assistant-1-Klick/YAML-Editor) mit den SML-Parser-, OTA-Härtungs- und PIN-/InF-Sequencer-Fixes aus `v0.1.4–v0.1.6` zusammenführt.

## Navigation im Wissens-Bundle

- **Architektur:** [Schichtenarchitektur](/architecture/layered-architecture.md), [Flash-Layout (1 MB & 512 KB)](/architecture/flash-layout.md), [2-Stufen-OTA & Release](/architecture/ota-and-release.md)
- **Hardware:** [ESP-01-Varianten](/hardware/esp01-variants.md), [IR-Lese-Schreib-Kopf](/hardware/ir-read-write-head.md)
- **Komponenten:** [Konfiguration & Provisioning](/components/config-and-provisioning.md), [24h-Verlauf (entfernt)](/components/history-storage.md), [Zähler-Parser & Profile](/components/meter-parsers-and-profiles.md), [Web-UI & REST-API](/components/web-ui-and-api.md), [MQTT & Home Assistant](/components/mqtt-and-home-assistant.md), [Diagnose & Logging](/components/diagnostics-and-logging.md), [WLAN-Patcher-Tools](/components/wifi-patcher-tooling.md)
- **Entscheidungen:** [ADR-0001: Projektstandards](/decisions/adr-0001-project-standards.md), [Tech-Stack C++/PlatformIO & Raw-Flash](/decisions/tech-stack-cpp-platformio.md)
- **Playbooks:** [Neues Zählerprofil hinzufügen](/playbooks/add-meter-profile.md), [Release & Flashen](/playbooks/release-and-flash.md)
- **Prüfungen (Attested Computations):** [Flash-Budget-Prüfung](/computations/flash-budget-check.md), [i18n-Vollständigkeit](/computations/i18n-completeness.md), [Wiki-Konformität](/computations/wiki-conformance.md)

[^concept-v3]: LumiWatt Konzept v3
[^adr-0001]: ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards
[^platformio-ini]: PlatformIO Build-Konfiguration
[^latest-json]: Aktuelles Release-Manifest
