# LumiWatt — Konzept v3

> Schlanke, spezialisierte Open-Source-Firmware für IR-Stromzähler-Leseköpfe auf **ESP-01S (1 MB Flash)**.

*Stand: 29.12.2026 · Repository: `https://github.com/weiti-spec/lumiWatt`*

---

## 1. Projektüberblick & Ziele

**LumiWatt** ist eine Plug-&-Play-Alternative zu Tasmota mit manuellen SML-Skripten — dediziert entwickelt für moderne elektronische Stromzähler (mMe). Statt komplizierter Skript-Konfigurationen und technischer Oberflächen bietet LumiWatt:

- Eine aufgeräumte, rein lokale Weboberfläche (Dashboard, 24h-Verlauf, Log, Einstellungen).
- Eine nahtlose Anbindung an **Home Assistant** (MQTT Auto-Discovery & Energy Dashboard) sowie generische MQTT-Broker.
- Eine klare **Open-Source-Architektur**, die Community-Beiträge für weitere Zählermodelle einfach macht.

**Referenzzähler #1:** **Iskra MT631-D1A52 (2023)** (SML 1.04, 9600 Baud, 8N1).

---

## 2. Hardware-Spezifikation & Rahmenbedingungen

### Eingesetzte Hardware & ESP-01-Kompatibilität
- **Primäres Release-Target:** ESP-01S (ESP8266EX, **1 MB Flash**, ~80 KB RAM / real ~35–45 KB freier Heap neben WLAN), **gesteckt**.
- **Weitere lokal unterstützte ESP-01-Modelle** (alle mit UART0 `RX = GPIO3`, `TX = GPIO1`, Flash-Modus `DOUT`):
  - **ESP-01 (1 MB, schwarzes PCB):** ESP8266EX, voller Funktionsumfang (TLS + 2-Stufen-OTA), `esp01_1m_*`.
  - **ESP-01 (512 KB, blaues PCB):** ESP8266EX, Lite-Build ohne BearSSL/TLS und ohne OTA (`esp01_512k_*`). Blaue LED teilt `GPIO1` (TX); keine internen 10 kΩ Pull-ups an `CH_PD`/`RST`/`GPIO0`/`GPIO2`.
  - **ESP-01M / ESP-01F:** ESP8285 (1 MB interner Flash), voller Funktionsumfang (`esp01m_*`), zwingend `DOUT`-Flash-Modus.
- **IR Lese-Schreib-Kopf (Volkszähler-kompatibel):**
  - SMD-bestückte Platine mit ESP-01S, Version **RX/TX mit Schmitt-Trigger** (`GPIO3` = RX, `GPIO1` = TX).
  - Integrierte LEDs für **Power**, **TX** (Senden) und **RX** (Empfangen).
  - IR-Diode und Fototransistor eingelötet (Abstand 6,5 mm), Empfänger am Lesekopf rechts.
  - Platinendurchmesser: 27 mm; Neodym-Ringmagnet: 25 mm außen / 20 mm innen / 3 mm Höhe.
  - Stromversorgung: **USB-C** (nach oben abgehend), +3,3 V bis +5 V — **nur Versorgungsspannung, kein USB-Serial-Wandler**.

### Technische Konsequenzen für die Firmware
1. **Kein `Serial`-Debug im Produktivbetrieb:** `UART0` (`GPIO1`/`GPIO3`) ist vollständig durch die IR-Schnittstelle belegt. Jede Debug-Ausgabe über `Serial` würde Datenmüll über die IR-LED senden. Alle Logs laufen daher über die Weboberfläche (und optional UDP-Syslog).
2. **Kein Hardware-Reset-Taster:** Da kein Taster vorhanden ist, wird ein **Power-Cycle-Notreset** eingebaut (z. B. 5× kurz hintereinander Strom aus/an setzt das WLAN zurück und startet den Konfigurations-AP).
3. **Flashen:**
   - Erstwechsel von vorinstalliertem Tasmota bequem per **Tasmota Web-OTA** möglich.
   - Da der ESP-01S **gesteckt** ist, dient ein USB-ESP01-Programmer als zuverlässiges Backup bei Entwicklung oder Wiederherstellung.

---

## 3. Technologie-Entscheidung (C++ / PlatformIO vs. Rust)

**Entscheidung:** **C++ mit PlatformIO (ESP8266 Arduino Core)**.

| Kriterium | C++ (PlatformIO / ESP8266 Core) | Rust (`esp8266-hal`) |
| :--- | :--- | :--- |
| **WLAN-Stack** | Vollständig, stabil, langjährig erprobt | **Kein nativer Wi-Fi-Stack** (`esp-hal` unterstützt nur die ESP32-Familie) |
| **TLS / HTTPS / OTA** | BearSSL & `eboot`-OTA integriert | Müsste über C-Bindings ans alte Non-OS-SDK geklebt werden |
| **Toolchain** | Standard-PlatformIO (1-Klick-Build) | Veralteter, gepatchter Xtensa-LLVM-Fork nötig |
| **1-MB-Flash-Kontrolle** | Sehr gut optimierbar (`-Os`, LTO, eigene Linker-Skripte) | Ohne fertigen Wi-Fi/TLS-Stack schwer kalkulierbar |

### Schichtenarchitektur (Testbarkeit & Portierbarkeit)
Kernlogik und Hardware-Zugriffe werden strikt getrennt:
- **Kernlogik (plattformunabhängig):** SML-/D0-Parser, Zählerprofil-Registry, 24h-Ringpuffer, Config-Serialisierung & Migration. → Direkt auf dem PC mit **native PlatformIO-Unit-Tests** gegen echte Zähler-Dumps testbar.
- **HAL / Plattformschicht (ESP8266):** UART/IR-TX, Flash-Storage, Wi-Fi, Webserver, MQTT/TLS, OTA, Logging. → Ermöglicht eine spätere Portierung auf z. B. **ESP32-C3** (wo auch Rust/RISC-V eine attraktive Option wäre).

---

## 4. 1-MB-Flash-Speicherlayout & Persistenz

Damit bei Updates **ausschließlich die Firmware** getauscht wird und **Einstellungen sowie der 24h-Verlauf garantiert erhalten bleiben**, wird der 1-MB-Flash fest partitioniert:

```text
0x000000 – 0x000FFF (  4 KB) │ eboot Bootloader
0x001000 – 0x0F6FFF (984 KB) │ Firmware & OTA-Staging-Bereich   ← wird bei Updates getauscht
─────────────────────────────┼──────────────────────────────────────────────────────────────
0x0F7000 – 0x0F8FFF (  8 KB) │ Config-Storage (2× 4 KB Ping-Pong + CRC32)  ← bleibt erhalten
0x0F9000 – 0x0FAFFF (  8 KB) │ 24h-History-Storage (2× 4 KB Append-Log)    ← bleibt erhalten
0x0FB000 – 0x0FFFFF ( 20 KB) │ ESP8266 SDK / RF-Kalibrierung (System)      ← bleibt erhalten
```

### 512-KB-Flash-Layout (ESP-01 Classic, `ld/lumiwatt_512k.ld`)
Für 512-KB-Module wird der Benutzerdatenbereich auf `0x077000–0x07AFFF` verschoben (Firmware-Limit **472 KB**, ohne BearSSL/TLS und ohne OTA):

```text
0x000000 – 0x000FFF (  4 KB) │ eboot Bootloader
0x001000 – 0x076FFF (472 KB) │ Firmware (Lite-Build ohne TLS & OTA)
─────────────────────────────┼──────────────────────────────────────────────────────────────
0x077000 – 0x078FFF (  8 KB) │ Config-Storage (2× 4 KB Ping-Pong + CRC32)  ← bleibt erhalten
0x079000 – 0x07AFFF (  8 KB) │ 24h-History-Storage (2× 4 KB Append-Log)    ← bleibt erhalten
0x07B000 – 0x07FFFF ( 20 KB) │ ESP8266 SDK / RF-Kalibrierung (System)      ← bleibt erhalten
```

### Design-Entscheidungen
- **Kein LittleFS:** Ein eigenes 16-KB-Flash-Modul spart gegenüber LittleFS (~64 KB Partition + ~30 KB Treiber-Code) rund **75 KB Programmspeicher**.
- **Stromausfallsicher (Ping-Pong):** Beim Speichern der Konfiguration wird immer zuerst der inaktive 4-KB-Sektor mit fortlaufender Revisionsnummer und CRC32-Prüfsumme beschrieben. Bei einem Stromausfall während des Schreibens bleibt der vorherige Stand gültig.
- **Verlustfreie Schema-Migration:** Die Config enthält eine `schemaVersion`. Neue Firmware-Versionen übernehmen bestehende Felder automatisch und befüllen nur neu hinzugekommene Felder mit Standardwerten.

---

## 5. WLAN-Vorkonfiguration in der `.bin`-Datei

Nutzer sollen vor dem Flashen ihre Heim-WLAN-Zugangsdaten direkt in die fertige `lumiwatt.bin` eintragen können, damit sich der ESP-01S beim ersten Start automatisch mit dem Heimnetzwerk verbindet — ohne Umweg über einen Setup-Hotspot.

### Fester Konfigurationsblock (`PROGMEM`)
Um Byte-Offsets beim Patchen nicht zu verschieben, enthält die Firmware einen fest platzierten, gepackten Block:

```cpp
struct __attribute__((packed)) ProvisioningBlock {
    char     magic[16];      // "LUMIWATT_WIFI_V1"
    char     ssid[33];       // max. 32 Zeichen + '\0'
    char     password[65];   // max. 64 Zeichen + '\0'
    char     deviceName[33]; // optional, max. 32 Zeichen + '\0'
    uint32_t crc32;          // Prüfsumme über alle vorherigen Felder
};
```

### Patch-Werkzeuge im Repository
1. **`tools/wifi-patcher.html`** — Einzelne, 100 % lokale HTML-Datei im Browser (kein Python, kein Server, keine Installation). Die WLAN-Zugangsdaten verlassen niemals den Rechner des Nutzers.
2. **`tools/patch_wifi.py`** — Python-CLI-Skript für Automatisierung und Power-User.

Beide Werkzeuge ersetzen den Block bytegenau, berechnen die Block-CRC32 sowie ggf. die ESP-Image-Prüfsumme neu und speichern eine personalisierte `lumiwatt-<lang>-patched.bin`. Da der `ProvisioningBlock` (`LUMIWATT_WIFI_V1`) über alle Sprach-Builds (`lumiwatt-{de,en,fr,es,it}.bin`) identisch aufgebaut ist, kann jede Sprach-`.bin` gleichermaßen gepatcht werden.

### Start-Priorität (OTA- & Reset-sicher)
1. **Gültige Config im Config-Storage (`0x0F7000`) vorhanden?**
   → Immer diese verwenden. Ein späteres Auto-Update mit einer ungepatchten `.bin` aus GitHub überschreibt niemals laufende Einstellungen.
2. **Flash jungfräulich (erster Start nach Erst-Flashen) + gültiger `.bin`-WLAN-Block vorhanden?**
   → Zugangsdaten einmalig in den Config-Storage übernehmen und direkt mit dem Heimnetzwerk verbinden. Bei Verbindungsfehler springt nach **60 Sekunden** automatisch der Backup-Konfigurations-AP an.
3. **Nach explizitem Factory Reset („Alle Daten löschen“):**
   → Ein Marker `factoryReset = true` im Config-Storage verhindert, dass eingebettete `.bin`-Daten ungewollt erneut importiert werden → sauberer Start im Backup-Konfigurations-AP.

---

## 6. Weboberfläche & REST-API (Zero-Graphics auf dem ESP)

### Grundprinzip
- Die Weboberfläche wird als **statische, gzip-komprimierte Single-Page-App** im Flash ausgeliefert und im Browser gecacht.
- Der ESP-01S **erzeugt keinerlei Grafiken oder SVGs**.
- Alle Diagramme (24h-Verläufe) werden vollständig **clientseitig im Browser** (z. B. über HTML5 `<canvas>`) aus reinen JSON-Arrays gezeichnet.
- **Mehrsprachigkeit gemäß `ADR-0001` (ein Build pro Sprache: `de, en, fr, es, it`):**
  - Alle fünf Sprachdateien werden im Repository zentral über i18n-Keys gepflegt (Fallback-Sprache `en`).
  - Beim Build wird ausschließlich das gewählte Sprachpaket (~1 KB gzipped) in die jeweilige Firmware eingebettet, um auf 1 MB Flash maximal Platz zu sparen.
  - Die C++-Firmware liefert ausschließlich sprachneutrale Status- und Fehler-Keys; der Browser löst sie über das eingebettete Sprachpaket auf und formatiert Zahlen sowie UTC-ISO-8601-Zeitstempel via `Intl` gemäß `lang`.

### REST-API-Endpunkte

| Methode & Pfad | Beschreibung |
| :--- | :--- |
| `GET /api/status` | Gerätename, kompilierte Sprache (`lang`: `"de" \| "en" \| "fr" \| "es" \| "it"`), UTC-ISO-8601-Zeitstempel, Live-Leistung (W), Zählerstände (kWh), Verbindungsstatus, Zähler-Diagnose, Uptime, freier Heap, Firmware-Version |
| `GET /api/history` | 24h-Verlauf als kompakte Zahlen-Arrays (96 × 15 min) für Bezug, Einspeisung und Ø-Leistung |
| `GET /api/logs` | Aktuelle Log-Einträge aus dem RAM-Ringpuffer inkl. Reboot-Grund |
| `GET /api/debug/ir-raw` | 5-Sekunden-IR-Rohdaten-Capture (Hex/ASCII) zur Zähler-Diagnose |
| `GET / POST /api/config` | Einstellungen lesen und validiert speichern |
| `POST /api/pin/send` | 4-stellige Zähler-PIN per IR-Sendediode (`GPIO1`) blinken |
| `POST /api/system/ota` | Update-Prüfung/Installation anstoßen oder manuelle `.bin`-Datei hochladen |
| `POST /api/system/reset` | Zweistufig ausgelöster Factory Reset oder Neustart |

### Struktur der Weboberfläche

#### A) Dashboard
1. **Gerätename** (Anzeige im Header, mDNS-Hostname `lumiwatt.local`, MQTT-ID und Home-Assistant-Gerätename).
2. **Aktueller Status:** Kompakte Statusanzeigen für:
   - **IR / Zähler:** Erkanntes Protokoll, Alter des letzten Telegramms, automatischer Hinweis bei fehlender PIN / deaktiviertem `InF`-Modus.
   - **WLAN:** Verbunden (SSID, Signalstärke/RSSI, IP) oder Backup-AP aktiv.
   - **MQTT / Home Assistant:** Verbunden / Getrennt / Deaktiviert (inkl. TLS-Status).
   - **System:** Uptime, freier RAM, Firmware-Version.
3. **Aktueller Verbrauch in W:** Große Echtzeit-Anzeige (positiv = Bezug, negativ = Einspeisung), Live-Polling alle 1–2 s.
4. **Bezogene Energie in kWh (`OBIS 1.8.0`)** + **24h-Verlauf** (clientseitig gerendert, 96 × 15-min-Werte).
5. **Eingespeiste Energie in kWh (`OBIS 2.8.0`)** + **24h-Verlauf** (optional einklappbar bei Einrichtungszählern ohne PV/Balkonkraftwerk).

#### B) Log & Diagnose
- **RAM-Ringpuffer (~2–3 KB):** Letzte ~50 Ereignisse im festen Format `[Zeit/Uptime] [LEVEL] [Modul] Nachricht` (ohne Heap-Fragmentierung).
- **Reboot-Grund:** Anzeige von `ESP.getResetReason()` nach Abstürzen oder Stromausfällen.
- **Konfigurierbares Log-Level:** `ERROR`, `WARN`, `INFO`, `DEBUG`.
- **Web-Live-Log & Export:** Filterbare Ansicht im Browser mit `.txt`-Export (inkl. anonymisierter Systeminfos) für Open-Source-Issue-Reports.
- **IR-Raw-Capture:** 5-Sekunden-Mitschnitt eines Zähler-Telegramms als Hex/ASCII-Dump zur Unterstützung neuer Zählermodelle.
- **Optionales UDP-Syslog:** Leichtgewichtige Weiterleitung an einen lokalen Log-Server (NAS, Raspberry Pi o. Ä.).

#### C) Einstellungen
1. **Gerätename:** Zentraler Name für UI, mDNS, MQTT und Home Assistant.
2. **Wi-Fi:**
   - **Home Wi-Fi:** WLAN-Scan, Auswahl/Eingabe von SSID & Passwort, optional statische IP.
   - **Backup-Konfigurations-WiFi:** Eigener Fallback-Access-Point mit konfigurierbarer SSID & Passwort sowie Captive Portal (`192.168.4.1`). Aktiviert sich automatisch, wenn das Home-WLAN nach Timeout (z. B. 60 s) nicht erreichbar ist. Zusätzlich existiert ein Power-Cycle-Notreset (5× Ein/Aus).
3. **Aktuelles Zählermodell:**
   - Standard **`Auto (SML)`** für die meisten modernen Messeinrichtungen.
   - Deklarative Profil-Tabelle in `PROGMEM`: **Iskra MT631-D1A52** (Referenz), sowie geplante Profile für u. a. eBZ, Easymeter, Landis+Gyr, Logarex, Holley und **D0-ASCII-Zähler** (mit Pull-Sequenz `/?!\r\n` über IR-TX).
   - Experten-Modus für eigene OBIS-Codes und Baudraten.
4. **Eingabe von PIN (Zähler-PIN-Assistent):**
   - Eingabe der 4-stelligen Netzbetreiber-PIN zur automatischen Übertragung per IR-Sendediode (`GPIO1`) mit modellspezifischem Blink-Timing (kurz/lang/Pause) und optionalem Aktivieren von `InF = ON`.
   - **Praxishinweis (Iskra MT631):** Beim MT631 liegt der optische Taster für die PIN-Eingabe räumlich getrennt neben/über dem Display (nicht direkt unter dem oberen rechten Magnetring). Die UI weist modellspezifisch darauf hin.
   - **Datenschutz:** Die PIN wird standardmäßig **nicht dauerhaft gespeichert** (nur für den Sendevorgang im RAM).
   - **Automatische Diagnose:** Sendet der Zähler nur ganze kWh ohne Momentanleistung, meldet der Status automatisch, dass PIN / `InF` am Zähler wahrscheinlich noch nicht aktiviert sind.
5. **Verbindung mit Home Assistant:**
   - Ein-Klick-Aktivierung für **MQTT Auto-Discovery** (Prefix konfigurierbar, Standard `homeassistant`).
   - Korrekte `device_class` (`energy` / `power`), `state_class` (`total_increasing` / `measurement`) und `unit_of_measurement`, sodass alle Sensoren direkt im **HA Energy Dashboard** erscheinen.
6. **MQTT-Einstellungen:**
   - Aktiv/Inaktiv, Broker-Host, Port, Benutzername, Passwort, Base-Topic, Sendeintervall, Retain & LWT (`online`/`offline`).
   - **TLS optional ein-/ausschaltbar:** Ist TLS deaktiviert, wird der schlanke `WiFiClient` genutzt — **0 KB RAM-Verbrauch** für BearSSL im Dauerbetrieb. Bei aktiviertem TLS wird `WiFiClientSecure` erst dynamisch angelegt (mit reduzierten MFLN-Puffern, optional CA-Zertifikat, SHA1-Fingerprint oder „Selbstsignierte Zertifikate erlauben“).
7. **Automatische Update-Funktion (OTA):**
   - Quelle: `main`-Branch unter `.release/` (siehe Abschnitt 8; der Legacy-Branch `releases` wird per Fast-Forward synchron gehalten).
   - Modus: *Aus / Nur benachrichtigen / Automatisch installieren* + Button *„Jetzt prüfen“* + manueller `.bin`-Upload.
   - **Sprachpassendes Update & Sprachwechsel:** Auto-Update lädt automatisch den Build passend zur installierten Sprache (`languages[currentLang]`). Optional kann in den Update-Einstellungen eine andere Zielsprache (`de / en / fr / es / it`) gewählt werden — dabei wird nur die Firmware getauscht.
   - **Garantie:** Nur die Firmware wird getauscht; Config-Storage (`0x0F7000`) und History-Storage (`0x0F9000`) bleiben vollständig unberührt.
   - **2-Stufen-OTA für 1 MB Flash:** Passt ein neues Image nicht direkt neben die laufende Firmware, übergibt LumiWatt den genauen Zielpfad (z. B. `v1.0.0/lumiwatt-de.bin`) und den erwarteten SHA-256-Hash im persistenten Config-/OTA-Handoff-Feld an das einzige, **sprachneutrale** `lumiwatt-updater.bin` (~280 KB, liest bestehendes Home-WLAN aus `0x0F7000`), startet neu und installiert dann das gewünschte Sprach-Binary inkl. SHA-256-Verifizierung.
8. **Alle Daten löschen (Factory Reset):**
   - Zweistufige Bestätigung in der UI → löscht Konfiguration und 24h-Verlauf, setzt den `factoryReset`-Marker und startet im Backup-Konfigurations-AP.

---

## 7. 24h-Verlauf (15-Minuten-Auflösung & stündliche Sicherung)

- **Datenstruktur:** 96 Slots à 15 Minuten (= 24 Stunden):
  - `uint16_t importWh` — bezogene Energie im Intervall (`0xFFFF` = keine Daten/Lücke)
  - `uint16_t exportWh` — eingespeiste Energie im Intervall (`0xFFFF` = keine Daten/Lücke)
  - `int16_t avgPowerW` — durchschnittliche Wirkleistung in W
  - Gesamtgröße: `96 × 6 Bytes = 576 Bytes` + Header & CRC32 ≈ **608 Bytes**.
- **Stündliche Flash-Sicherung (Append-Log):**
  - Die 2× 4-KB-Sektoren (`0x0F9000–0x0FAFFF`) speichern bis zu 6 Snapshots pro Sektor, bevor gelöscht werden muss.
  - Bei stündlicher Sicherung entspricht das ca. **730 Löschzyklen/Jahr** — bei 100.000 spezifizierten Flash-Zyklen ergibt das eine rechnerische Lebensdauer von **über 100 Jahren**.
- **Zeitbasis:** Automatische Synchronisation via NTP. Ohne Internetverbindung dient ein relativer Zeitstempel (bzw. Abgleich mit der Browser-Uhrzeit beim Öffnen der UI) als Fallback.

---

## 8. Release- & Update-Workflow (`main`-Branch, `.release/`)

Releases werden direkt im **`main`**-Branch unter `.release/` abgelegt — mit **einem Firmware-Binary pro Sprache**, **einem gemeinsamen, sprachneutralen Updater** und archivierten älteren Versionsordnern. Der Legacy-Branch `releases` wird für bestehende `v0.1.0`-Geräte per Fast-Forward synchron gehalten:

```text
main/
└── .release/
    ├── latest.json
    └── v1.0.0/
        ├── lumiwatt-de.bin
        ├── lumiwatt-en.bin
        ├── lumiwatt-fr.bin
        ├── lumiwatt-es.bin
        ├── lumiwatt-it.bin
        └── lumiwatt-updater.bin   # sprachneutral, 1× pro Version
```

- **Manifest-URL (direkt ohne HTTP-Redirect, minimaler RAM-Bedarf):**
  `https://raw.githubusercontent.com/weiti-spec/lumiWatt/main/.release/latest.json`
- **Beispiel `latest.json` (UTC ISO-8601 & alle 5 Sprachen gemäß `ADR-0001`):**
  ```json
  {
    "version": "1.0.0",
    "releasedAt": "2026-12-29T20:00:00Z",
    "minUpdaterVersion": "1.0.0",
    "updater": {
      "path": "v1.0.0/lumiwatt-updater.bin",
      "size": 286720,
      "sha256": "<hex-sha256>"
    },
    "languages": {
      "de": { "path": "v1.0.0/lumiwatt-de.bin", "size": 491520, "sha256": "<hex-sha256>" },
      "en": { "path": "v1.0.0/lumiwatt-en.bin", "size": 491520, "sha256": "<hex-sha256>" },
      "fr": { "path": "v1.0.0/lumiwatt-fr.bin", "size": 491520, "sha256": "<hex-sha256>" },
      "es": { "path": "v1.0.0/lumiwatt-es.bin", "size": 491520, "sha256": "<hex-sha256>" },
      "it": { "path": "v1.0.0/lumiwatt-it.bin", "size": 491520, "sha256": "<hex-sha256>" }
    },
    "releaseNotes": {
      "de": "Erstes Release mit Iskra-MT631-Unterstützung.",
      "en": "Initial release with Iskra MT631 support.",
      "fr": "Première version avec prise en charge de l'Iskra MT631.",
      "es": "Primera versión con soporte para Iskra MT631.",
      "it": "Prima versione con supporto per Iskra MT631."
    }
  }
  ```
- **PlatformIO-Build-Matrix & Automatisierung:**
  - Environments in `platformio.ini`: `esp01s_de`, `esp01s_en`, `esp01s_fr`, `esp01s_es`, `esp01s_it` (per Build-Flag `-DLUMIWATT_LANG=\"<lang>\"`), `esp01s_updater` und `native`.
  - Eine GitHub-Actions-Pipeline führt bei Pushes auf `main` (sobald `LUMIWATT_VERSION` erhöht wurde), bei Git-Tags (`v*`) oder per manuellem `workflow_dispatch` automatisch die Versionsprüfung (`scripts/check_version.py`), Unit-Tests und die i18n-Vollständigkeitsprüfung (`de, en, fr, es, it`) aus, baut alle fünf Sprach-Binaries sowie den gemeinsamen Updater, prüft das 1-MB-Größenlimit für **jedes** Binary, berechnet alle SHA-256-Prüfsummen, committet `.release/vX.Y.Z/` und `.release/latest.json` auf `main` (ältere Versionen bleiben erhalten), setzt das Tag `vX.Y.Z` und zieht `releases` per Fast-Forward nach.

---

## 9. Geplante Projektstruktur & Roadmap

### Geplante Repository-Struktur
```text
lumiWatt/
├── platformio.ini
├── src/
│   ├── core/          # Plattformunabhängig (SML/D0-Parser, Profile, History, Config)
│   ├── hal/           # ESP8266-Adapter (FlashStorage, IrPort, WifiManager, Logger)
│   ├── net/           # WebServer, REST-API, MQTT/TLS, HA-Discovery, OTA
│   └── web/           # Statische SPA (HTML/JS/CSS → gzip Header)
│       └── i18n/      # Sprachpakete: de.json, en.json, fr.json, es.json, it.json
├── updater/           # Schlankes, sprachneutrales lumiwatt-updater.bin (2-Stufen-OTA)
├── test/              # Native PC-Unit-Tests (inkl. Iskra MT631 SML-Dumps & i18n-Check)
├── tools/
│   ├── wifi-patcher.html
│   └── patch_wifi.py
└── docs/
    ├── adr/
    │   └── ADR-0001-projektstandards.md
    └── concept/
        └── conzept_v.3.md
```

### Meilensteine
1. **Meilenstein 1 — Basis & Zähler:** PlatformIO-Setup, Flash-Storage (Config + History), `.bin`-WLAN-Patcher + Fallback-AP, SML-Parser getestet mit echtem **Iskra MT631-D1A52**, RAM-Ringpuffer-Logging.
2. **Meilenstein 2 — Web UI & 24h-Verlauf:** REST-API, statisches Frontend mit browserseitigen 24h-Diagrammen (HTML5 `<canvas>`), 15-min-Ringpuffer mit stündlicher Flash-Sicherung, Web-Log & IR-Raw-Capture.
3. **Meilenstein 3 — Smart Home & PIN:** MQTT (inkl. optionalem TLS), Home Assistant Auto-Discovery, deklarative Zählerprofil-Tabelle + IR-PIN-Assistent.
4. **Meilenstein 4 — OTA & Open-Source-Release:** 2-Stufen-Updater, GitHub-Actions-Pipeline für Releases direkt auf `main` (`.release/`), Factory Reset & Power-Cycle-Reset, Dokumentation & Community-Beitragsleitfaden.
