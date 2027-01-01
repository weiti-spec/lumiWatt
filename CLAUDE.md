# CLAUDE.md

Die verbindliche Projekt- und Wissenskonfiguration für dieses Repository liegt in **[AGENTS.md](AGENTS.md)**.

Bitte lies vor jeder Aufgabe:
1. [AGENTS.md](AGENTS.md) — 3-Schichten-Architektur (LLM Wiki), OKF-v0.2-Regeln, Workflows (`Ingest` / `Query` / `Lint`) und LumiWatt-Leitplanken (ADR-0001).
2. [docs/wiki/index.md](docs/wiki/index.md) — Einstiegspunkt in das OKF-v0.2-Wissens-Bundle (Progressive Disclosure).

Wichtigste Kurzregeln:
- Dateien unter `docs/raw/` sind **unveränderlich** — niemals bearbeiten oder löschen.
- Nach Änderungen im Wiki `python scripts/validate_wiki.py` ausführen.
- Nach Änderungen an Firmware-Pfaden (`src/`, `updater/`, `ld/`, `platformio.ini`, `scripts/build_web.py`) die `LUMIWATT_VERSION` in `platformio.ini` erhöhen und die relevanten Tests ausführen.
