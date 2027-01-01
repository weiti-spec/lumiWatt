---
type: Component
title: "24h-Verlauf (History-Storage, entfernt in v0.2.0)"
description: "Veraltet: Der 24h-Verlauf wurde in v0.2.0 zugunsten einer reinen, schneller aktualisierten Live-Darstellung entfernt."
tags: [component, history, flash, ringbuffer, deprecated]
status: deprecated
generated: { by: antigravity/gemini, at: 2027-01-01T21:40:00Z }
sources:
  - id: storage-if
    resource: ../../../src/core/storage_interface.h
    title: Flash-Sektoradressen in storage_interface.h
    author: process:repo
    last_modified: 2027-01-01T21:40:00Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Status (Entfernt in v0.2.0)

> **Deprecated / Entfernt:** Ab LumiWatt **v0.2.0** gibt es keinen lokalen 24h-Verlauf mehr. Die Module `src/core/history.{h,cpp}`, die Route `GET /api/history` sowie die `<canvas>`-Verlaufsdiagramme wurden entfernt.

## Gründe & neues Verhalten

- **Reine Live-Darstellung:** Das Dashboard zeigt Momentanleistung (W), Bezug (`1.8.0`) und Einspeisung (`2.8.0`) als klare KPI-Werte ohne Verlaufsdiagramme ([Web-UI & REST-API](/components/web-ui-and-api.md)).
- **Deutlich schnellere Aktualisierung:** Das Dashboard fragt `/api/status` standardmäßig **jede Sekunde** ab (wählbar `1 / 2 / 5 / 10 s`), und der Standard für das MQTT-Sendeintervall liegt bei **2 Sekunden** mit vorkonfigurierten Intervallen (`1, 2, 5, 10, 15, 30, 60, 300 s` oder benutzerdefiniert `1–3600 s`, siehe [MQTT & Home Assistant](/components/mqtt-and-home-assistant.md)).
- **Keine periodischen Flash-Schreibzyklen:** Durch den Wegfall der stündlichen Sicherung werden im laufenden Betrieb keine Zählerdaten mehr in den Flash geschrieben. Die früheren Sektoren `0x0F9000–0x0FAFFF` (1 MB) bzw. `0x079000–0x07AFFF` (512 KB) bleiben im [Flash-Layout](/architecture/flash-layout.md) reserviert/ungenutzt, damit die Config-Sektoren bei OTA-Updates unverändert an ihrem festen Offset bleiben.[^storage-if]

# Historischer Stand (v0.1.x / Konzept v3)

Im ursprünglichen Konzept war ein 96 × 15-Minuten-Ringpuffer (2×4-KB-Append-Log, grob `~608 Bytes` geschätzt, in `v0.1.x` auf `640 Bytes` ausgerichtet) vorgesehen.[^concept-v3] Diese Beschreibung bleibt zur Nachvollziehbarkeit erhalten, entspricht aber ab `v0.2.0` nicht mehr der aktiven Firmware.

[^storage-if]: Flash-Sektoradressen in storage_interface.h
[^concept-v3]: LumiWatt Konzept v3
