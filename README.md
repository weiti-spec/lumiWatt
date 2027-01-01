# LumiWatt

Schlanke, spezialisierte Open-Source-Firmware für IR-Stromzähler-Leseköpfe auf Basis des **ESP-01S (1 MB Flash)**.

LumiWatt ersetzt umständliche Tasmota-SML-Skripte durch eine übersichtliche Plug-&-Play-Lösung mit schneller, reiner Live-Weboberfläche, einstellbaren Sendeintervallen und direkter Home-Assistant-Integration.

> **Status:** Firmware **v0.2.1** implementiert — Entwickler-Wiki (OKF v0.2) unter [docs/wiki/index.md](docs/wiki/index.md), Agenten-Schema unter [AGENTS.md](AGENTS.md), Original-Konzept (Rohquelle) unter [docs/raw/concept/conzept_v.3.md](docs/raw/concept/conzept_v.3.md).

## Geplante Kernfunktionen

- **Schnelle Live-Weboberfläche (ohne Historie):** Schlanke, gecachte SPA mit reinen JSON-APIs und direkter Anzeige der Live-Werte (Momentanleistung, Bezug `1.8.0`, Einspeisung `2.8.0`). Standard-Aktualisierung **1 s** (wählbar `1 / 2 / 5 / 10 s`).
- **Mehrsprachigkeit (ein Build pro Sprache):** Alle fünf Sprachen (`de, en, fr, es, it`) werden als eigene, schlanke Release-Builds (`lumiwatt-<lang>.bin`) veröffentlicht — inkl. sprachpassendem Auto-Update und verlustfreiem Sprachwechsel per OTA.
- **Konfigurierbare Sendeintervalle:** MQTT-Sendeintervall standardmäßig **2 s** mit sinnvollen Voreinstellungen (`1, 2, 5, 10, 15, 30, 60, 300 s`) oder benutzerdefiniert (`1–3600 s`). Keine periodischen Flash-Schreibzyklen im Dauerbetrieb.
- **Optionaler Web-UI-PIN-Schutz:** Standardmäßig deaktiviert, bei Bedarf in den Einstellungen aktivier- und änderbar (Standard-PIN **`123456`**, 4–12 Ziffern, serverseitige Token-Prüfung, 5× Power-Cycle hebt die Sperre im Notfall auf).
- **Home Assistant Integration (Auto-Discovery & manuelle YAML-Vorlage):** Zusammengeführte Karte „MQTT & Home Assistant“ mit „Speichern & verbinden“, konkretem Verbindungs-Fehlerstatus, `configuration_url`-Gerätelink, Diagnosesensor (`rssi`), HA-Birth-Reannounce sowie optionaler eingeklappter `configuration.yaml`-Vorlage (MQTT/REST, Kopier-Fallback & `.yaml`-Download).
- **WLAN-Vorkonfiguration in der `.bin`-Datei:** Eigene WLAN-Zugangsdaten können vor dem Flashen lokal per Browser (`tools/wifi-patcher.html`) oder Python-Skript (`tools/patch_wifi.py`) direkt in die Firmware gepatcht werden.
- **Einstellungserhaltendes 2-Stufen-OTA:** Automatische Updates aus dem `main`-Branch unter `.release/` (der Legacy-Branch `releases` wird per Fast-Forward synchron gehalten). Nur die Firmware wird getauscht — alle Einstellungen bleiben erhalten.
- **Smart Home & Sicherheit:** Home Assistant MQTT Auto-Discovery (Energy Dashboard) sowie **optional ein-/ausschaltbares MQTT-TLS** (ohne unnötigen RAM-Verbrauch bei deaktiviertem TLS).
- **Zähler-PIN-Assistent:** Übertragung der 4-stelligen Netzbetreiber-PIN per IR-Sendediode (`GPIO1`) mit modellspezifischem Timing (PIN wird nicht dauerhaft gespeichert).
- **Logging & Diagnose:** RAM-Ringpuffer-Log mit Web-Ansicht, `.txt`-Export, 5-Sekunden-IR-Raw-Capture und optionalem UDP-Syslog.
- **Backup-Konfigurations-AP & Power-Cycle-Reset:** Automatischer Fallback-Hotspot bei fehlendem Heim-WLAN und Notfall-Reset ohne Hardware-Taster (5× Ein/Aus).

## Installation

### 1. Passende Firmware-Datei wählen (`lumiwatt-<lang>.bin`)

LumiWatt wird als schlankes Einzel-Binary pro Sprache veröffentlicht:

| Sprache | Release-Datei | PlatformIO-Build |
| :--- | :--- | :--- |
| Deutsch | `lumiwatt-de.bin` | `.pio/build/esp01s_de/firmware.bin` |
| Englisch | `lumiwatt-en.bin` | `.pio/build/esp01s_en/firmware.bin` |
| Französisch | `lumiwatt-fr.bin` | `.pio/build/esp01s_fr/firmware.bin` |
| Spanisch | `lumiwatt-es.bin` | `.pio/build/esp01s_es/firmware.bin` |
| Italienisch | `lumiwatt-it.bin` | `.pio/build/esp01s_it/firmware.bin` |

Fertige Release-Dateien liegen im `main`-Branch unter `.release/<version>/` (und werden für ältere `v0.1.0`-Geräte per Fast-Forward in `releases` gespiegelt). Ein späterer Sprachwechsel ist jederzeit verlustfrei per OTA in den Einstellungen möglich.

### 2. Optional: WLAN-Zugangsdaten einbetten & direkt aufspielen

Mit dem erweiterten **Patcher & Deployer** ([tools/wifi-patcher.html](tools/wifi-patcher.html)) kannst du SSID, Passwort und optional den Gerätenamen lokal in die `.bin`-Datei einbetten **und** sie anschließend direkt aufspielen oder speichern:

- **Empfohlen (alle Funktionen inkl. USB-Serial & Tasmota-Status):**
  ```sh
  python tools/patcher_server.py
  ```
  Startet einen schlanken, rein lokalen Server auf `http://127.0.0.1:8765` (ohne Zusatzpakete) und öffnet [tools/wifi-patcher.html](tools/wifi-patcher.html) im Browser.
- **Standalone:** [tools/wifi-patcher.html](tools/wifi-patcher.html) lässt sich auch direkt per Doppelklick (`file://`) öffnen — dann stehen USB-Stick-Speicherung/Download und ein Tasmota-Upload-Formular bereit (für **Web Serial** verlangen Chrome/Edge zwingend `http://localhost`).
- **Per Python-CLI (nur WLAN / optional statische IP patchen):**
  ```sh
  python tools/patch_wifi.py lumiwatt-de.bin --ssid "DEIN_WLAN" --password "DEIN_PASSWORT" --name "LumiWatt"
  # optional mit statischer IPv4 (Standard ist DHCP):
  python tools/patch_wifi.py lumiwatt-de.bin --ssid "DEIN_WLAN" --password "DEIN_PASSWORT" --ip 192.168.178.50 --gateway 192.168.178.1 --subnet 255.255.255.0 --dns 192.168.178.1
  ```
  Optional lässt sich das Ergebnis prüfen:
  ```sh
  python tools/patch_wifi.py lumiwatt-de-patched.bin --verify
  ```

### 3. Auf den ESP-01S flashen

#### Weg A: Direkt per Patcher & Deployer (Tasmota HTTP Web-OTA)
1. Starte `python tools/patcher_server.py` und wähle deine `lumiwatt-<lang>.bin` (oder ohne Patch `tasmota-minimal.bin.gz`).
2. Wähle den Tab **Tasmota (HTTP OTA)**, gib die lokale IP-Adresse (z. B. `192.168.178.50`) und optional das Web-Passwort ein.
3. Klicke auf **Auf Tasmota aufspielen** (überträgt per `POST /u2` inkl. `Referer` und Statusprüfung).

*Alternativ manuell in der Tasmota-Weboberfläche:* **Firmware Upgrade → Upgrade by file upload**.

> **Tipp:** Meldet Tasmota zu wenig freien Programmspeicher, spiele zuerst `tasmota-minimal.bin.gz` (ohne WLAN-Patch) und anschließend `lumiwatt-<lang>.bin` auf.

#### Weg B: Direkt per Patcher & Deployer (USB-ESP01-Programmer) oder `esptool`
1. Stecke den ESP-01S im Flash-Modus (`GPIO0` auf `GND`) in einen USB-ESP01-Programmer.
2. Wähle im Patcher (`http://127.0.0.1:8765`, Chrome/Edge/Opera) den Tab **USB-Programmer (ESP-01S)** und klicke auf **Mit USB-Programmer verbinden & flashen** (`0x00000`, `dout`).
3. *Alternativ per CLI:*
   ```sh
   esptool.py --chip esp8266 --port COM3 --baud 115200 write_flash -fm dout 0x00000 lumiwatt-de-patched.bin
   ```
   *(Unter Linux/macOS den Port z. B. durch `/dev/ttyUSB0` ersetzen.)*
4. Stecke den ESP-01S wieder auf den IR-Lesekopf und versorge ihn über USB-C mit Strom.

#### Weg C: Auf USB-Speicherstick / Datei speichern
Im Tab **USB-Stick / Datei** lässt sich die (gepatchte) `.bin`-Datei per Speicher-Dialog (`showSaveFilePicker`) direkt auf einen USB-Stick schreiben oder klassisch herunterladen.

### 4. Erster Start & Einrichtung

- **Mit eingebetteten WLAN-Daten:** Das Gerät verbindet sich automatisch mit deinem Heim-WLAN und ist unter `http://lumiwatt.local` (bzw. unter der IP aus deinem Router) erreichbar.
- **Ohne WLAN-Daten oder nach 60 s Verbindungs-Timeout:** LumiWatt startet automatisch den Backup-Konfigurations-AP:
  - **SSID:** `LumiWatt-Setup`
  - **Standard-Passwort:** `lumiwatt1234`
  - **Adresse:** `http://192.168.4.1` (Captive Portal)
- **Power-Cycle-Notreset:** Falls der Zugriff verloren geht (kein Hardware-Taster vorhanden), den Strom **5× kurz hintereinander aus- und wieder einschalten** — das WLAN wird zurückgesetzt und der Backup-AP startet.
- **Zähler-PIN-Assistent:** Sendet dein Zähler nur ganze kWh ohne Momentanleistung, öffne **Einstellungen → Zähler-PIN-Assistent** und übertrage die 4-stellige PIN (inkl. optionalem `InF = ON`). Die PIN wird nicht dauerhaft gespeichert.
  - *Hinweis Iskra MT631:* Der optische Taster für die PIN-Eingabe liegt räumlich getrennt neben/über dem Display (nicht direkt unter dem oberen rechten Magnetring).

### 5. Selbst bauen & testen (Entwickler)

```sh
# i18n-Vollständigkeit prüfen (de, en, fr, es, it) und OKF-v0.2-Wiki validieren
python scripts/test_i18n.py
python scripts/validate_wiki.py

# Native C++-Unit-Tests (1 MB & 512 KB Flash-Layout: SML/D0, CRC, Config, History, UTC)
pio test -e native -e native_512k

# Alle 5 ESP-01S-Release-Firmwares und den 2-Stufen-Updater bauen
pio run -e esp01s_de -e esp01s_en -e esp01s_fr -e esp01s_es -e esp01s_it -e esp01s_updater

# Lokale Builds für weitere ESP-01-Modelle (Beispiel: Deutsch)
pio run -e esp01_1m_de       # ESP-01 (1 MB, schwarzes PCB)
pio run -e esp01_512k_de     # ESP-01 (512 KB, blaues PCB, Lite ohne TLS/OTA)
pio run -e esp01m_de         # ESP-01M / ESP-01F (1 MB intern, ESP8285)

# Flash-Budgets (1 MB & 512 KB) und WLAN-Patcher prüfen
python scripts/check_sizes.py
python scripts/test_patcher.py
```

#### Lokales Flashen weiterer ESP-01-Modelle

Alle ESP-01-Modelle werden im Flash-Modus `dout` an Offset `0x00000` geflasht (für `esp01_512k_*`, `esp01_1m_*` und `esp01m_*` erfolgt die Erstellung lokal per PlatformIO; `.release/` enthält weiterhin die `ESP-01S`-Release-Binaries):

```sh
esptool.py --chip esp8266 --port COM3 --baud 115200 write_flash -fm dout 0x00000 .pio/build/esp01_512k_de/firmware.bin
```

#### Release & Versionierung (Git-Workflow)

- Releases werden direkt auf `main` unter `.release/<version>/` (inkl. `.release/latest.json`) veröffentlicht; ältere Versionsordner bleiben archiviert.
- Jede Firmware-Änderung (`src/`, `updater/`, `ld/`, `platformio.ini`, `scripts/build_web.py`) **muss** eine neue SemVer-Version (`LUMIWATT_VERSION`) in `platformio.ini` erhalten — dies wird automatisch durch `scripts/check_version.py` in CI und Release geprüft.
- Ein Push auf `main` mit erhöhter `LUMIWATT_VERSION` (oder ein Tag `vX.Y.Z` bzw. manuelles `workflow_dispatch`) führt alle Tests aus, baut alle fünf Sprach-Binaries sowie den Updater, committet `.release/vX.Y.Z/` und `.release/latest.json` direkt auf `main`, erstellt das Tag `vX.Y.Z` und zieht den Legacy-Branch `releases` per Fast-Forward nach.

## Ziel-Hardware

Alle unterstützten ESP-01-Modelle nutzen die standardmäßige Volkszähler-kompatible UART0-Belegung (`RX = GPIO3`, `TX = GPIO1` mit Schmitt-Trigger, USB-C nur zur Stromversorgung).

| Modell | MCU | Flash | PlatformIO-Envs | Flash-Layout | TLS / OTA | Hinweise |
| :--- | :--- | ---: | :--- | :--- | :--- | :--- |
| **ESP-01S** | ESP8266EX | 1 MB | `esp01s_{de,en,fr,es,it}` + `esp01s_updater` | `ld/lumiwatt_1m.ld` | Voll (TLS + 2-Stufen-OTA) | Primäres Release-Target; interne Pull-ups, blaue LED auf `GPIO2` |
| **ESP-01 (1 MB)** | ESP8266EX | 1 MB | `esp01_1m_{de,en,fr,es,it}` | `ld/lumiwatt_1m.ld` | Voll (TLS + 2-Stufen-OTA) | Schwarzes PCB; lokal gebaut; `DOUT`-Flash-Modus |
| **ESP-01 (512 KB)** | ESP8266EX | 512 KB | `esp01_512k_{de,en,fr,es,it}` | `ld/lumiwatt_512k.ld` | Deaktiviert (Lite-Build) | Klassisches blaues PCB; ohne BearSSL/TLS & OTA; blaue LED teilt `GPIO1` (TX); keine internen 10 kΩ Pull-ups an `CH_PD`/`RST`/`GPIO0`/`GPIO2` |
| **ESP-01M / ESP-01F** | ESP8285 | 1 MB (intern) | `esp01m_{de,en,fr,es,it}` | `ld/lumiwatt_1m.ld` | Voll (TLS + 2-Stufen-OTA) | Lokal gebaut; zwingend `DOUT`-Flash-Modus für internen ESP8285-Flash |

- **IR Lese-Schreib-Kopf** (Volkszähler-kompatibel, RX `GPIO3` / TX `GPIO1` mit Schmitt-Trigger, USB-C nur zur Stromversorgung)
- **Referenzzähler #1:** **Iskra MT631-D1A52 (2023)** (SML 1.04, 9600 8N1) — erweiterbar durch deklarative Zählerprofile

## Roadmap

1. **Meilenstein 1:** PlatformIO-Setup, Flash-Storage (Config & History), `.bin`-WLAN-Patcher + Fallback-AP, SML-Parser für Iskra MT631, Basis-Logging.
2. **Meilenstein 2:** REST-API, statisches Frontend mit browserseitigen 24h-Diagrammen, 15-min-Ringpuffer + stündliche Sicherung, Web-Log & IR-Raw-Capture.
3. **Meilenstein 3:** MQTT (optionales TLS), Home Assistant Auto-Discovery, Zählerprofile & IR-PIN-Assistent.
4. **Meilenstein 4:** 2-Stufen-OTA-Updater, GitHub-Actions-Release-Workflow (`main`-Branch, `.release/`), Factory/Power-Cycle-Reset & Dokumentation.

## Dokumentation

- [Entwickler-Wiki (OKF v0.2): docs/wiki/index.md](docs/wiki/index.md)
- [Wiki-Änderungsprotokoll: docs/wiki/log.md](docs/wiki/log.md)
- [Agenten-Schema & LLM-Wiki-Workflows (AGENTS.md)](AGENTS.md)
- [ADR-0001: Projekt-, Architektur- und Qualitätsstandards](docs/wiki/decisions/adr-0001-project-standards.md)
- [Original-Konzept v3 (unveränderliche Rohquelle)](docs/raw/concept/conzept_v.3.md)
