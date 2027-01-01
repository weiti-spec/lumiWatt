# LumiWatt — Rohquellen (`docs/raw/`)

Dieses Verzeichnis bildet **Schicht 1 (Raw Sources)** der 3-Schichten-LLM-Wiki-Architektur.

## Unveränderlichkeitsregel

- Dateien unter `docs/raw/` sind **unveränderliche Primärquellen** (Source of Truth).
- Ein LLM-Agent **liest** aus `docs/raw/`, **ändert oder löscht** darin jedoch niemals Inhalte.
- Aktualisierungen, Korrekturen, Querverweise und Widersprüche zu neuerem Code-Stand werden ausschließlich in **Schicht 2 (`docs/wiki/`)** gepflegt und dort explizit mit Quellenverweis (`sources` + `[^id]`) markiert.

## Struktur

| Verzeichnis | Inhalt |
| :--- | :--- |
| `adr/` | Unveränderte Architektur-Entscheidungsdokumente (z. B. `ADR-0001-projektstandards.md`) |
| `concept/` | Ursprüngliche Konzeptdokumente (z. B. `conzept_v.3.md`) |
| `assets/` | Lokale Anhänge, Diagramme, Zähler-Dumps (SML/D0) und Screenshots |

## Neue Rohquelle aufnehmen (Ingest)

1. Die neue Quelldatei (Artikel, Spezifikation, Zähler-Dump, Meeting-Notiz, ADR) unverändert in einen passenden Unterordner unter `docs/raw/` legen.
2. Den Agenten anweisen, die Quelle gemäß [AGENTS.md](../../AGENTS.md) zu **ingesten**:
   - Relevante OKF-v0.2-Konzeptseiten unter `docs/wiki/` erstellen oder aktualisieren.
   - Abweichungen zu älteren Quellen oder zum aktuellen Quellcode explizit kennzeichnen.
   - `index.md` und `docs/wiki/log.md` aktualisieren.
   - `python scripts/validate_wiki.py` ausführen.
