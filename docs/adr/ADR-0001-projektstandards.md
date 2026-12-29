# ADR-0001: Verbindliche Projekt-, Architektur- und Qualitätsstandards

- **ID:** ADR-0001
- **Status:** Accepted
- **Datum:** 2026-12-29
- **Geltungsbereich:** LumiWatt (Firmware C++, Web-UI, Tools, Dokumentation & KI-Agenten)

---

## Kontext

LumiWatt ist als Open-Source-Firmware für elektronische Stromzähler auf dem **ESP-01S (1 MB Flash)** mit stark begrenztem RAM/Flash sowie einer browserbasierten Weboberfläche geplant. Um von Beginn an konsistente Qualität, Wartbarkeit, Sicherheit und internationale Nutzbarkeit sicherzustellen — sowohl für menschliche Mitwirkende als auch für KI-Coding-Agenten — werden verbindliche Querschnittsstandards in diesem ADR festgehalten.

---

## Entscheidungen

### 1. Mehrsprachigkeit (i18n: `de, en, fr, es, it`)

- **Keine hartcodierten Texte:** Alle nutzersichtbaren Strings (UI-Labels, Buttons, Fehlermeldungen, Tooltips, Validierungen, Benachrichtigungen) müssen über i18n-Keys ausgelagert werden.
- **Vollständigkeitspflicht:** Bei jedem neuen oder geänderten Key müssen immer **alle fünf Sprachen (`de, en, fr, es, it`)** gleichzeitig gepflegt werden — keine leeren Strings oder fehlenden Übersetzungen.
- **Konsistente Keys & Fallback:** Sprechende, hierarchische Keys verwenden (z. B. `meter.error.sml_crc_invalid`, `wifi.error.connect_timeout`, `ota.error.sha256_mismatch`) und die definierte Fallback-Sprache **`en`** einhalten.
- **Lokalisierung:** Zahlen, Einheiten/Währungen, Pluralformen und Datums-/Zeitangaben ausschließlich über Browser-Locale-APIs (`Intl.NumberFormat`, `Intl.DateTimeFormat`, `Intl.PluralRules`) formatieren, niemals manuell per String-Verkettung.
- **LumiWatt-Umsetzung (ESP-01S, 1 MB Flash — ein Release-Build pro Sprache):** Um das knappe 1-MB-Flash-Budget optimal zu nutzen und beliebig weitere Sprachen skalieren zu können, wird **pro Sprache ein eigenes Firmware-Binary (`lumiwatt-{de,en,fr,es,it}.bin`)** gebaut. Alle fünf Sprachdateien werden im Repository vollständig gepflegt und durch CI geprüft (Fallback `en`), jeder Build bündelt jedoch nur das jeweilige Sprachpaket (~1 KB gzipped). Ein Sprachwechsel bleibt jederzeit verlustfrei per OTA möglich (Einstellungen und 24h-Verlauf bleiben erhalten). Die C++-Firmware liefert an der API ausschließlich sprachneutrale Status- und Fehler-Keys (keine lokalisierten Prosatexte in C++).

### 2. Zeitpunkte & Zeitzonen (UTC ISO-8601)

- **Speicherung & Austausch:** Alle Zeitstempel in APIs, Payloads, Logs, Manifesten und Dokumentation/Wiki strikt in **UTC im ISO-8601-Format** speichern und übertragen (z. B. `2026-12-29T19:59:52Z` oder mit Millisekunden `2026-12-29T19:59:52.000Z`).
- **Embedded-Speicher & NTP:** Intern im kompakten Flash- und RAM-Ringpuffer des ESP-01S dürfen Zeitpunkte platzsparend als 32-Bit-UTC-Unix-Epoch (`uint32_t`) abgelegt werden. An jeder externen Schnittstelle (REST-API, MQTT, Web-Log) erfolgt die Ausgabe strikt als UTC ISO-8601. Solange kein NTP-Sync vorliegt, wird explizit `null` zusammen mit `uptimeSec` geliefert (keine erfundenen Datumsangaben).
- **Darstellung:** Die Umrechnung in die lokale Zeitzone und sprachspezifische Formatierung (`de, en, fr, es, it`) erfolgt **ausschließlich in der Browser-UI-Schicht**.
- **Reine Kalenderdaten:** Für Daten ohne Uhrzeit (z. B. Release-Datum, ADR-Datum, Tagesstichtag) explizit `YYYY-MM-DD` verwenden, damit Zeitzonenverschiebungen keinen falschen Tag erzeugen.
- **Vergleiche:** Zeitvergleiche, Sortierungen, 15-Minuten-Bucket-Grenzen und Ablaufprüfungen immer auf UTC-Basis durchführen.

### 3. Sicherheit & Validierung (Security by Design)

- **Eingabevalidierung:** Alle externen Eingaben (UI, REST-API, MQTT-/OTA-Manifeste, IR-SML-/D0-Frames, `.bin`-Patch-Blöcke, hochgeladene Dateien) an den Systemgrenzen strikt gegen Schema-, Längen-, Typ- und Prüfsummengrenzen (CRC32/SHA-256) validieren.
- **Least Privilege:** Funktionen, Dienste und Speicherzugriffe erhalten nur die minimal nötigen Berechtigungen. Konkret für LumiWatt:
  - Keine dauerhafte Speicherung der Zähler-PIN (nur kurzzeitig im RAM für den Sendevorgang).
  - Gespeicherte WLAN- und MQTT-Passwörter werden über `GET /api/config` niemals im Klartext zurückgegeben.
  - Zerstörerische Aktionen wie der Factory Reset werden zweistufig abgesichert.
- **Abhängigkeiten:** Keine unnötigen Drittanbieter-Pakete hinzufügen (insbesondere keine schweren JavaScript-Frameworks im Browser-UI). Neue Dependencies vor Aufnahme auf Wartung/Aktivität, Audits, Sicherheitsrisiken, Ressourcenbedarf und Open-Source-Lizenz prüfen.

### 4. Code-Qualität & Fehlerbehandlung

- **Kleine, klare Einheiten:** Funktionen fokussiert halten (Single Responsibility), strikte Typisierung nutzen (z. B. C++ `enum class`, feste Puffer statt unkontrollierter Heap-`String`-Fragmentierung auf dem ESP8266) und bestehende Projektkonventionen einhalten.
- **Explizite Fehlerbehandlung:** Keine stillen `catch`-Blöcke oder verschluckten Fehlercodes. Interne Fehlercodes (`ErrorCode`) sauber von lokalisierten Nutzerfehlermeldungen (i18n-Keys) trennen.

### 5. Tests & Verifikation

- **Testpflicht für Kernlogik:** Neue Funktionen und Bugfixes müssen durch automatisierte Tests abgesichert werden — insbesondere:
  - SML-/D0-Parser (inkl. echter Zähler-Dumps wie Iskra MT631)
  - Kryptografie & Prüfsummen (CRC32, SHA-256, OTA-Verifizierung)
  - Flash-Storage & `schemaVersion`-Migration
  - UTC-/ISO-8601- & 15-Minuten-History-Logik
  - **i18n-Vollständigkeitstest** (automatische Prüfung auf fehlende oder leere Keys in `de, en, fr, es, it`)
- **Checks vor Abschluss:** Vor Abschluss jeder Aufgabe relevante Unit-Tests, Linter, Typechecks und die 1-MB-Flash-Größenprüfung ausführen und alle Fehler beheben.

### 6. Arbeitsweise des Coding-Agenten

- **Kontext zuerst:** Vor Änderungen das Projekt-/KI-Wiki (`INDEX.md`, sobald angelegt) sowie die relevanten ADRs und Dateien lesen.
- **Fokussierte Änderungen:** Nur das ändern, was zur aktuellen Aufgabe gehört; keine ungefragten Groß-Refactorings.
- **Nachfragen bei kritischen Entscheidungen:** Bei Unklarheiten zu Kryptografie/TLS, Zähler-/Behörden-Vorgaben, Datenmodell, Flash-Layout, OTA-/Sync-Verhalten oder Sicherheitsgrenzen nicht raten, sondern gezielt nachfragen.
- **Nachvollziehbare Übergabe:** Am Ende kurz zusammenfassen, was geändert wurde, welche Doku-/Wiki-Einträge aktualisiert wurden und welche Tests/Checks gelaufen sind.

---

## Konsequenzen

### Vorteile
- Einheitliche, internationale Nutzererfahrung in fünf Sprachen (`de, en, fr, es, it`).
- Winzige Firmware durch Verlagerung von Formatierung, Übersetzung und Diagrammen in den Browser.
- Fehlerfreie Zeitstempel- und Zeitzonenbehandlung über alle APIs, Logs und Verlaufswerte.
- Klare Leitplanken für Open-Source-Beiträge und KI-gestützte Entwicklung.

### Trade-offs & Mehraufwand
- Jeder neue UI-Text erfordert zeitgleich fünf Übersetzungen (durch CI-Test abgesichert).
- Geringer zusätzlicher Flash-Bedarf (~1 KB gzip-komprimiert je Sprach-Build statt ~4–5 KB für alle fünf zusammen); dafür baut die CI-Matrix fünf Sprach-Binaries sowie einen gemeinsamen, sprachneutralen Updater.

---

## Verweise

- [Konzept v3](../concept/conzept_v.3.md)
- [README](../../README.md)
