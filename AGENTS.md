# AGENTS.md — LumiWatt Agenten-Schema (LLM Wiki + OKF v0.2)

Diese Datei ist die verbindliche **Schicht 3 (Schema)** für KI-Coding-Agenten im LumiWatt-Repository (ESP-01-Familie Firmware, aktuell `LUMIWATT_VERSION = 0.1.3` in `platformio.ini`, letztes Release `.release/latest.json = 0.1.2`).

## 1. 3-Schichten-Wissensarchitektur (LLM Wiki)

Das Projekt folgt dem **LLM-Wiki-Muster** mit einem konformen **Open Knowledge Format (OKF) v0.2 Knowledge Bundle**:

| Schicht | Pfad | Eigentümer & Regel |
| :--- | :--- | :--- |
| **1. Raw Sources** | `docs/raw/` | **Unveränderliche Primärquellen** (ADRs, Konzeptdokumente, Zähler-Dumps, Assets). Der Agent liest sie, **ändert oder löscht sie niemals**. |
| **2. Wiki (OKF v0.2)** | `docs/wiki/` | **Persistentes, verlinktes Wissens-Bundle**, das vom Agenten erstellt und aktuell gehalten wird. |
| **3. Schema** | `AGENTS.md` (`CLAUDE.md` verweist hierher) | Verbindliche Struktur-, Format- und Workflow-Regeln für jede Sitzung. |

### Kontext-zuerst-Regel (Progressive Disclosure)

Vor jeder inhaltlichen Analyse oder Code-Änderung:
1. Zuerst [docs/wiki/index.md](docs/wiki/index.md) lesen.
2. Danach gezielt die relevanten Bereichs-`index.md`-Dateien und Konzeptseiten öffnen.
3. Bei Detailfragen oder Widersprüchen den aktuellen Quellcode (`src/`, `updater/`, `ld/`, `scripts/`, `tools/`) und die verlinkten Rohquellen unter `docs/raw/` gegenprüfen.

---

## 2. Standard-Operationen

### Ingest (neue Rohquelle einarbeiten)
1. Rohquelle in `docs/raw/` vollständig lesen (nicht verändern).
2. Betroffene OKF-Konzeptseiten unter `docs/wiki/` erstellen oder aktualisieren (typisch mehrere verknüpfte Seiten).
3. **Abweichungen & Evolutionen explizit markieren:** Wenn eine neue Quelle oder der Quellcode einer älteren Quelle widerspricht (z. B. `LUMIWATT_WIFI_V1` → `LUMIWATT_WIFI_V2`), den Unterschied klar dokumentieren statt ihn still zu überschreiben.
4. Betroffene Verzeichnis-`index.md` und ggf. `docs/wiki/index.md` aktualisieren.
5. In `docs/wiki/log.md` unter dem aktuellen UTC-Datum (`## YYYY-MM-DD`, neueste Einträge oben) einen Eintrag ergänzen: `* **Ingest**: ...`.
6. `python scripts/validate_wiki.py` ausführen und alle Fehler beheben.

### Query (Fragen beantworten & Wissen sichern)
1. Einstieg über `docs/wiki/index.md`, dann gezielt relevante Konzeptseiten lesen.
2. Antworten mit Quellenverweisen (`sources` / verlinkte Konzeptseiten) belegen.
3. Wiederverwendbare Synthesen, Vergleiche oder Erkenntnisse als neue Konzeptseite in `docs/wiki/` ablegen, im passenden `index.md` verlinken und in `docs/wiki/log.md` protokollieren (`* **Creation**: ...` oder `* **Update**: ...`).

### Lint (Gesundheitsprüfung des Wikis)
1. `python scripts/validate_wiki.py` ausführen (prüft Schema, Frontmatter, Links, Fußnoten, `index.md`-Abdeckung, `log.md`-Sortierung, Waisen-Seiten und `stale_after`).
2. Stichprobenartig gegen Quellcode (`src/`, `platformio.ini`, `.release/latest.json`) und `docs/raw/` auf veraltete Aussagen oder fehlende Konzepte prüfen.
3. Ergebnis in `docs/wiki/log.md` dokumentieren (`* **Lint**: ...`).

---

## 3. Verbindliche OKF-v0.2-Konventionen (`docs/wiki/`)

- **Reservierte Dateinamen (immer kleingeschrieben):** `index.md` und `log.md` dürfen keine Konzeptseiten sein.
  - **Root-`docs/wiki/index.md`:** Einzige `index.md`, die Frontmatter enthalten darf — und zwar ausschließlich `okf_version: "0.2"`.
  - **Unterverzeichnis-`index.md`:** Kein Frontmatter. Listet alle Konzepte und Unterordner mit Kurzbeschreibung.
  - **`docs/wiki/log.md`:** Kein Frontmatter. Chronologisch absteigend (neueste Einträge oben) unter `## YYYY-MM-DD`-Überschriften.
- **Konzeptdateien (alle anderen `.md`-Dateien in `docs/wiki/`):**
  - Müssen einen parsebaren YAML-Frontmatter-Block besitzen.
  - **Pflichtfeld:** `type` (z. B. `Overview`, `Architecture`, `Hardware`, `Component`, `API`, `Tool`, `Decision`, `Playbook`, `Reference`, `Attested Computation`).
  - **Empfohlene Felder:** `title`, `description`, `resource`, `tags`. Strings mit `: ` oder `#` in doppelte Anführungszeichen setzen.
  - **Provenienz:** `sources` als Liste von Objekten mit `resource` (Pflicht pro Eintrag), `id` (stabiler Schlüssel für Fußnoten), `title`, optional `author` und `last_modified`.
  - **Einzelaussagen belegen:** Markdown-Fußnoten `[^id]` müssen sowohl einem `sources[].id` als auch einer Fußnotendefinition `[^id]: <title>` am Dokumentende entsprechen.
  - **Trust & Lifecycle:** `generated: { by, at }`, optional `verified` (Liste oder einzelnes `{ by, at }`), `status: draft | stable | deprecated`, optional `stale_after`.
  - **Actor-Konvention:**
    - Agenten/Tools: `<producer>/<version>` (z. B. `antigravity/gemini`)
    - Menschen: `human:<id>` (nur bei echter menschlicher Freigabe — **niemals erfinden!**)
    - Automatisierte Prozesse: `process:<id>`
  - **Attested Computation (`type: Attested Computation`):** Pflichtfeld `runtime`, dazu `parameters`, `computation` (Pfad zur Datei oder Inline-Codeblock unter `# Computation`), `executor: { resource, receipt }`, `attester: { resource }`.
- **Verlinkung:**
  - Innerhalb von `docs/wiki/`: Bundle-relative Markdown-Links mit führendem `/` (z. B. `[Flash-Layout](/architecture/flash-layout.md)`).
  - Zu Dateien außerhalb von `docs/wiki/`: Relative Pfade (z. B. `../../raw/adr/ADR-0001-projektstandards.md` oder `../../../src/core/config.h`).
- **Zeitstempel:** Ausschließlich UTC ISO-8601 (`YYYY-MM-DDTHH:MM:SSZ`) für Zeitpunkte; `YYYY-MM-DD` für reine Kalenderdaten.

---

## 4. LumiWatt-Entwicklungsleitplanken (aus ADR-0001)

Vollständige Details stehen in [docs/wiki/decisions/adr-0001-project-standards.md](docs/wiki/decisions/adr-0001-project-standards.md) und der Rohquelle [docs/raw/adr/ADR-0001-projektstandards.md](docs/raw/adr/ADR-0001-projektstandards.md).

1. **i18n (`de, en, fr, es, it`):** Keine hartcodierten UI-Texte. Jeder neue/geänderte Key muss gleichzeitig in allen fünf Sprachen (`src/web/i18n/*.json`) gepflegt werden (Fallback `en`). Die Firmware liefert nur sprachneutrale Keys.
2. **UTC ISO-8601:** Alle APIs, Logs, Manifeste und Wiki-Zeitstempel in UTC ISO-8601. Ohne NTP-Sync explizit `null` + `uptimeSec`. Lokale Formatierung ausschließlich im Browser über `Intl.*`.
3. **Sicherheit & Hardware-Grenzen:**
   - **Kein `Serial`-Debug** auf UART0 (`GPIO1`/`GPIO3` gehören dem IR-Lesekopf).
   - **Keine dauerhafte Speicherung** der Zähler-PIN (nur im RAM während des Sendevorgangs).
   - **Keine Klartext-Passwörter** über `GET /api/config`.
   - Eingaben strikt gegen Länge, Typ, Bereich und Prüfsummen (CRC32 / CRC-16 / SHA-256) validieren.
4. **Code-Qualität:** Keine ungefragten Groß-Refactorings; feste Puffer statt unkontrollierter Heap-`String`-Fragmentierung auf ESP8266; explizite `enum class ErrorCode`.
5. **Versionierungspflicht (SemVer):** Jede Änderung unter `src/`, `updater/`, `ld/`, `platformio.ini` oder `scripts/build_web.py` erfordert eine streng höhere `LUMIWATT_VERSION` in `platformio.ini` (geprüft durch `scripts/check_version.py`).
6. **Nachvollziehbare Übergabe:** Am Ende jeder Aufgabe kurz zusammenfassen, was geändert wurde, welche Wiki-/Log-Einträge aktualisiert wurden und welche Checks liefen.

---

## 5. Prüf- und Build-Befehle

```sh
# Wiki-Konformität (OKF v0.2) & Selbsttest
python scripts/validate_wiki.py --self-test
python scripts/validate_wiki.py

# Versionierung, Guard-Tests & i18n
python scripts/check_version.py --mode ci
python scripts/test_version.py
python scripts/test_i18n.py

# Native C++-Unit-Tests (1 MB & 512 KB Layout)
pio test -e native -e native_512k

# Firmware-Builds (Release-Targets + lokale ESP-01-Varianten)
pio run -e esp01s_de -e esp01s_en -e esp01s_fr -e esp01s_es -e esp01s_it -e esp01s_updater
pio run -e esp01_1m_de -e esp01_512k_de -e esp01m_de

# Flash-Budgets & WLAN-Patcher
python scripts/check_sizes.py
python scripts/test_patcher.py
```
