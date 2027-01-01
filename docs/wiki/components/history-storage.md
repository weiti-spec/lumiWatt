---
type: Component
title: "24h-Verlauf (History-Storage)"
description: 96 x 15-Minuten-Ringpuffer als flash-schonendes 2x4-KB-Append-Log mit stündlicher Sicherung.
resource: ../../../src/core/history.h
tags: [component, history, flash, ringbuffer, utc]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: history-h
    resource: ../../../src/core/history.h
    title: HistoryStore Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Datenstruktur & Ringpuffer

`HistoryStore` hält **96 Slots** à 15 Minuten (24 Stunden) mit `HISTORY_MAGIC = 0x4C574853` (`"LWHS"`) und `HISTORY_VERSION = 1`.[^history-h]

| Feld | Typ | Bedeutung |
| :--- | :--- | :--- |
| `importWh` | `uint16_t` | Bezogene Energie im 15-min-Intervall (`0xFFFF` = `HISTORY_GAP`)[^history-h] |
| `exportWh` | `uint16_t` | Eingespeiste Energie im 15-min-Intervall (`0xFFFF` = `HISTORY_GAP`)[^history-h] |
| `avgPowerW` | `int16_t` | Durchschnittliche Wirkleistung in W (`-32768` = `HISTORY_POWER_GAP`)[^history-h] |

- Ein `HistorySlot` belegt exakt **6 Bytes** (`static_assert`).[^history-h]
- Ein vollständiger `HistoryRecord` ist mit Padding auf exakt **640 Bytes** (`HISTORY_RECORD_SIZE`) ausgerichtet, sodass genau **6 Snapshots pro 4-KB-Sektor** (`HISTORY_RECORDS_PER_SECTOR = 6`) gespeichert werden.[^history-h]

> **Abweichung zur Rohquelle (`conzept_v.3.md`):** Das Konzept schätzte die Snapshot-Größe grob auf `~608 Bytes`.[^concept-v3] Die tatsächliche Implementierung polstert `HistoryRecord` explizit auf **640 Bytes**, um eine exakte 6-Slot-Sektorausrichtung im [Flash-Layout](/architecture/flash-layout.md) sicherzustellen.[^history-h]

# Flash-Schonung & Zeitbasis

- Die 2×4-KB-Sektoren werden als Append-Log betrieben (`shouldHourlyPersist()`): bei stündlicher Sicherung ergeben sich ca. 730 Löschzyklen pro Jahr.[^concept-v3][^history-h]
- Mit gültigem NTP-Sync erfolgt das Bucketing nach UTC-Epoch (`lastBucketEpoch`), ohne Sync relativ über `uptimeSec`. Die externe Ausgabe erfolgt über [Web-UI & REST-API](/components/web-ui-and-api.md) gemäß [ADR-0001](/decisions/adr-0001-project-standards.md).

[^history-h]: HistoryStore Header
[^concept-v3]: LumiWatt Konzept v3
