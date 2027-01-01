---
type: Component
title: "Diagnose & Logging"
description: Statischer RAM-Ringpuffer, 5s-IR-Raw-Capture, Reset-Grund und optionales UDP-Syslog.
resource: ../../../src/core/ring_logger.h
tags: [component, logging, diagnostics, syslog, ir-raw]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: logger-h
    resource: ../../../src/core/ring_logger.h
    title: RingLogger Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: ir-h
    resource: ../../../src/hal/ir_port.h
    title: IrPort Header (Raw Capture)
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Statischer RAM-Ringpuffer (`RingLogger`)

Da `UART0` für den [IR-Lese-Schreib-Kopf](/hardware/ir-read-write-head.md) belegt ist, ersetzt `RingLogger` jegliche `Serial`-Debug-Ausgabe ohne Heap-Fragmentierung:[^logger-h][^concept-v3]

- **Kapazität:** `LOG_RING_CAPACITY = 48` Einträge[^logger-h]
- **Nachrichtenlänge:** max. `LOG_MSG_MAX_LEN = 48` Bytes (inkl. Nullterminator)[^logger-h]
- **Struktur pro `LogEntry`:** `utcEpoch` (`0` bei fehlendem Sync), `uptimeSec`, `LogLevel` (`Error`, `Warn`, `Info`, `Debug`), `LogModule` (`System`, `Wifi`, `Meter`, `History`, `Mqtt`, `Ota`, `Pin`, `Web`), `msg[48]`.[^logger-h]
- **Sink-Interface:** Über `setSink()` wird optional der `SyslogClient` (UDP-Weiterleitung an lokale Log-Server) angebunden.[^logger-h][^concept-v3]

> **Abweichung zur Rohquelle (`conzept_v.3.md`):** Das Konzept nannte `~50` Einträge;[^concept-v3] die Implementierung legt exakt **`48` Einträge** fest.[^logger-h]

# Weitere Diagnosefunktionen

- **5-Sekunden-IR-Raw-Capture:** `IrPort` puffert Rohbytes bis `IR_RAW_CAPTURE_MAX = 512` Bytes für den Export über `GET /api/debug/ir-raw` ([Web-UI & REST-API](/components/web-ui-and-api.md)).[^ir-h]
- **Reboot-Grund:** Über `ESP.getResetReason()` im Log-Endpunkt sichtbar.[^concept-v3]

[^logger-h]: RingLogger Header
[^ir-h]: IrPort Header (Raw Capture)
[^concept-v3]: LumiWatt Konzept v3
