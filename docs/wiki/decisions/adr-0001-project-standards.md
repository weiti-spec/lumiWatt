---
type: Decision
title: "ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards"
description: Querschnittsstandards für i18n (de/en/fr/es/it), UTC ISO-8601, Sicherheit, Code-Qualität, Tests und KI-Agenten.
resource: ../../raw/adr/ADR-0001-projektstandards.md
tags: [adr, decision, standards, i18n, utc, security, testing]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: adr-0001
    resource: ../../raw/adr/ADR-0001-projektstandards.md
    title: "ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards"
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Kernentscheidungen (Accepted, 2026-12-29)

Die verbindliche Originalquelle liegt unverändert unter `docs/raw/adr/ADR-0001-projektstandards.md`.[^adr-0001]

1. **Mehrsprachigkeit (`de, en, fr, es, it`):** Keine hartcodierten UI-Texte; alle fünf Sprachen müssen vollständig gepflegt sein (Fallback `en`), geprüft durch [i18n-Vollständigkeit](/computations/i18n-completeness.md). Ein eigenes Release-Binary pro Sprache (`lumiwatt-<lang>.bin`), Firmware liefert nur sprachneutrale Keys.[^adr-0001]
2. **Zeitpunkte & Zeitzonen (UTC ISO-8601):** Externe Schnittstellen, Logs, Manifeste und Doku strikt in UTC ISO-8601 (`null` + `uptimeSec` ohne NTP-Sync). Intern im Flash/RAM `uint32_t`-Unix-Epoch. Lokale Formatierung nur im Browser (`Intl.*`). Reine Kalenderdaten als `YYYY-MM-DD`.[^adr-0001]
3. **Sicherheit & Validierung:** Strikte Eingabevalidierung an Systemgrenzen (Schema, Länge, Typ, CRC32/SHA-256). Least Privilege: keine dauerhafte PIN-Speicherung, keine Klartext-Passwörter in `GET /api/config`, zweistufiger Factory Reset, keine unnötigen JS-Frameworks.[^adr-0001]
4. **Code-Qualität & Fehlerbehandlung:** Fokussierte Funktionen, strikte Typisierung (`enum class ErrorCode`), feste Puffer statt unkontrollierter Heap-`String`-Fragmentierung, keine verschluckten Fehlercodes.[^adr-0001]
5. **Tests & Verifikation:** Automatisierte Tests für Parser, Prüfsummen/Krypto, Storage/Migration, UTC/History und i18n sowie Flash-Budget-Prüfung ([Flash-Budget-Prüfung](/computations/flash-budget-check.md)).[^adr-0001]
6. **Arbeitsweise des Coding-Agenten:** Kontext zuerst (`docs/wiki/index.md` + relevante ADRs), fokussierte Änderungen, bei kritischen Entscheidungen nachfragen, nachvollziehbare Übergabe.[^adr-0001]

[^adr-0001]: ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards
