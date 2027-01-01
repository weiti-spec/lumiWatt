---
type: Component
title: "Zähler-Parser & Profile"
description: Streaming-Parser für SML 1.04 und IEC 62056-21 (D0), 9 deklarative Profile und nicht-blockierender IR-PIN-Blinker.
resource: ../../../src/core/meter_profiles.cpp
tags: [component, sml, d0, obis, meter-profiles, pin, ir]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: profiles-cpp
    resource: ../../../src/core/meter_profiles.cpp
    title: Deklarative Zählerprofile in meter_profiles.cpp
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: sml-h
    resource: ../../../src/core/sml_parser.h
    title: SmlParser Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: d0-h
    resource: ../../../src/core/d0_parser.h
    title: D0Parser Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: ir-h
    resource: ../../../src/hal/ir_port.h
    title: IrPort Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# Streaming-Parser

- **`SmlParser` (`src/core/sml_parser.h`):** Byteweiser Streaming-Parser für SML 1.04 mit CRC-16/X-25-Prüfung und festem Puffer `SML_MAX_FRAME_SIZE = 1024`.[^sml-h] Standard-OBIS-Codes: `1.0.1.8.0.255` (Bezug), `1.0.2.8.0.255` (Einspeisung), `1.0.16.7.0.255` (Wirkleistung).[^profiles-cpp]
- **`D0Parser` (`src/core/d0_parser.h`):** Zeilenbasierter ASCII-Parser für IEC 62056-21 (D0) mit `D0_MAX_LINE_SIZE = 128` und optionaler Pull-Sequenz `/?!\r\n` über IR-TX.[^d0-h][^profiles-cpp]

# Deklarative Zählerprofile (`src/core/meter_profiles.cpp`)

Alle 9 implementierten Profile inkl. i18n-Key und PIN-Timing:[^profiles-cpp]

| ID | Protokoll | Framing | Pull-Sequenz | PIN-Hinweis-Key |
| :--- | :--- | :--- | :--- | :--- |
| `auto_sml` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `iskra_mt631` | SML | 9600 8N1 | — | `pin.hint.iskra_mt631` (vgl. [IR-Kopf](/hardware/ir-read-write-head.md)) |
| `ebz_dd3` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `easymeter_q3a` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `landis_e320` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `logarex_lk13` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `holley_dtz541` | SML | 9600 8N1 | — | `pin.hint.generic` |
| `d0_generic` | D0 | 300 7E1 | `/?!\r\n` | `pin.hint.generic` |
| `custom` | SML (konfigurierbar) | 9600 8N1 | — | `pin.hint.generic` |

Wie ein weiteres Profil angelegt wird, beschreibt das [Playbook: Neues Zählerprofil hinzufügen](/playbooks/add-meter-profile.md).

# Nicht-blockierender IR-PIN-Blinker (`IrPort`)

`IrPort::startPinSend()` steuert eine nicht-blockierende State-Machine (`WakeOn`, `WakeOff`, `DigitOn`, `DigitOff`, `InterDigit`, `InfOn`, `Done`) über `GPIO1` mit dem modellspezifischen `PinTiming`.[^ir-h] Die 4-stellige PIN wird ausschließlich im RAM gehalten und nach Abschluss sofort überschrieben (gemäß [ADR-0001](/decisions/adr-0001-project-standards.md) Least Privilege).[^ir-h] Zusätzlich stellt `IrPort` das 5-Sekunden-Raw-Capture für [Diagnose & Logging](/components/diagnostics-and-logging.md) bereit.[^ir-h]

[^profiles-cpp]: Deklarative Zählerprofile in meter_profiles.cpp
[^sml-h]: SmlParser Header
[^d0-h]: D0Parser Header
[^ir-h]: IrPort Header
