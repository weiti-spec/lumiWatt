---
type: Playbook
title: Neues Zählerprofil hinzufügen
description: Schritt-für-Schritt-Anleitung zum Hinzufügen eines neuen Zählerprofils in Firmware, i18n und Web-UI.
tags: [playbook, meter-profile, i18n, sml, d0]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: profiles-cpp
    resource: ../../../src/core/meter_profiles.cpp
    title: Deklarative Zählerprofile in meter_profiles.cpp
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: adr-0001
    resource: ../../raw/adr/ADR-0001-projektstandards.md
    title: "ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards"
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Schritte

1. **Profil definieren:** Neuen Eintrag in `src/core/meter_profiles.cpp` ergänzen (`id`, `nameKey`, Protokoll `MeterProtocol::Sml` oder `D0`, Baudrate, Framing, Pull-Sequenz, OBIS-Codes, `PinTiming`, `pinHintKey`).[^profiles-cpp] Details siehe [Zähler-Parser & Profile](/components/meter-parsers-and-profiles.md).
2. **Übersetzungen pflegen:** `nameKey` (und ggf. neuen `pinHintKey`) gemäß [ADR-0001](/decisions/adr-0001-project-standards.md) in **allen fünf** Sprachdateien unter `src/web/i18n/{de,en,fr,es,it}.json` ergänzen.[^adr-0001]
3. **Auswahloption ergänzen:** Passendes `<option>`-Element in `src/web/index.html` hinzufügen.
4. **Version erhöhen:** Da `src/` geändert wurde, `LUMIWATT_VERSION` in `platformio.ini` erhöhen (siehe [OTA & Release](/architecture/ota-and-release.md)).
5. **Prüfen:**
   ```sh
   python scripts/test_i18n.py
   pio test -e native -e native_512k
   python scripts/check_version.py --mode ci
   ```
   Die i18n-Prüfung ist als [i18n-Vollständigkeit](/computations/i18n-completeness.md) hinterlegt.

[^profiles-cpp]: Deklarative Zählerprofile in meter_profiles.cpp
[^adr-0001]: ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards
