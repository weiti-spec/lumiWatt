---
type: Hardware
title: IR-Lese-Schreib-Kopf
description: Volkszähler-kompatible IR-Schnittstelle, UART0-Belegung und Folgen für Debugging und Reset.
tags: [hardware, ir, uart0, gpio1, gpio3, iskra-mt631]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Mechanische & elektrische Spezifikation

- **Platine:** Volkszähler-kompatibler IR-Lese-Schreib-Kopf mit Schmitt-Trigger (27 mm Durchmesser, Ringmagnet 25/20/3 mm).[^concept-v3]
- **UART0-Belegung:** `GPIO3` = RX (Fototransistor), `GPIO1` = TX (IR-Sendediode).[^concept-v3]
- **LEDs & Optik:** LEDs für Power, TX und RX; IR-Diode/Fototransistor mit 6,5 mm Abstand (Empfänger rechts).[^concept-v3]
- **Stromversorgung:** USB-C (+3,3 V bis +5 V) — **nur Stromversorgung, kein USB-Serial-Wandler**.[^concept-v3]

# Technische Konsequenzen für die Firmware

1. **Kein `Serial`-Debug im Produktivbetrieb:** Jede Ausgabe über `Serial` würde Daten über die IR-TX-Diode (`GPIO1`) senden. Stattdessen laufen Logs über [Diagnose & Logging](/components/diagnostics-and-logging.md) (RAM-Ringpuffer, Web-UI, optional UDP-Syslog).[^concept-v3]
2. **Kein Hardware-Reset-Taster:** Das Zurücksetzen erfolgt per **Power-Cycle-Notreset** (5× kurz hintereinander Strom aus/an; siehe [Konfiguration & Provisioning](/components/config-and-provisioning.md)).[^concept-v3]
3. **Flashen:** Erstwechsel von Tasmota per Web-OTA (`/u2`) oder im USB-ESP01-Programmer (siehe [Release & Flashen](/playbooks/release-and-flash.md)).[^concept-v3]

# Praxishinweis Iskra MT631

Beim Referenzzähler **Iskra MT631-D1A52 (2023)** liegt der optische Taster für die PIN-Eingabe räumlich getrennt neben/über dem Display (nicht direkt unter dem oberen rechten Magnetring). Die Weboberfläche zeigt diesen Hinweis profilabhängig über `pin.hint.iskra_mt631` (siehe [Zähler-Parser & Profile](/components/meter-parsers-and-profiles.md)).[^concept-v3]

[^concept-v3]: LumiWatt Konzept v3
