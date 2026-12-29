# LumiWatt

Schlanke, spezialisierte Open-Source-Firmware für IR-Stromzähler-Leseköpfe auf Basis des **ESP-01S (1 MB Flash)**.

LumiWatt ersetzt umständliche Tasmota-SML-Skripte durch eine übersichtliche Plug-&-Play-Lösung mit lokaler Weboberfläche, 24h-Verlauf und direkter Home-Assistant-Integration.

> **Status:** Firmware **v0.1.0** implementiert — Architektur- und Funktionskonzept unter [docs/concept/conzept_v.3.md](docs/concept/conzept_v.3.md), Entwickler-Wiki unter [docs/wiki/INDEX.md](docs/wiki/INDEX.md).

## Geplante Kernfunktionen

- **Zero-Graphics-Weboberfläche:** Schlanke, gecachte SPA mit reinen JSON-APIs; alle 24h-Diagramme werden direkt im Browser des Endanwenders (HTML5 `<canvas>`) gezeichnet.
- **Mehrsprachigkeit (ein Build pro Sprache):** Alle fünf Sprachen (`de, en, fr, es, it`) werden als eigene, schlanke Release-Builds (`lumiwatt-<lang>.bin`) veröffentlicht — inkl. sprachpassendem Auto-Update und verlustfreiem Sprachwechsel per OTA.
- **Live-Werte & 24h-Verlauf:** Momentanleistung (W), Bezug (`1.8.0`) und Einspeisung (`2.8.0`) in kWh mit 15-Minuten-Auflösung (96 Werte) und flash-schonender stündlicher Sicherung.
- **WLAN-Vorkonfiguration in der `.bin`-Datei:** Eigene WLAN-Zugangsdaten können vor dem Flashen lokal per Browser (`tools/wifi-patcher.html`) oder Python-Skript (`tools/patch_wifi.py`) direkt in die Firmware gepatcht werden.
- **Einstellungserhaltendes 2-Stufen-OTA:** Automatische Updates aus dem `releases`-Branch (`.release/`). Nur die Firmware wird getauscht — alle Einstellungen und der 24h-Verlauf bleiben erhalten.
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

Fertige Release-Dateien liegen im `releases`-Branch unter `.release/<version>/`. Ein späterer Sprachwechsel ist jederzeit verlustfrei per OTA in den Einstellungen möglich.

### 2. Optional: WLAN-Zugangsdaten vor dem Flashen einbetten

Wenn sich der ESP-01S beim ersten Start direkt mit deinem Heim-WLAN verbinden soll, kannst du SSID, Passwort und optional den Gerätenamen vor dem Flashen lokal in die `.bin`-Datei schreiben:

- **Im Browser (empfohlen, 100 % lokal):** Datei [tools/wifi-patcher.html](tools/wifi-patcher.html) öffnen, `.bin`-Datei auswählen, WLAN-Daten eingeben und `lumiwatt-<lang>-patched.bin` herunterladen. Die Zugangsdaten verlassen deinen Rechner nicht.
- **Per Python-CLI:**
  ```sh
  python tools/patch_wifi.py lumiwatt-de.bin --ssid "DEIN_WLAN" --password "DEIN_PASSWORT" --name "LumiWatt"
  ```
  Optional lässt sich das Ergebnis prüfen:
  ```sh
  python tools/patch_wifi.py lumiwatt-de-patched.bin --verify
  ```

### 3. Auf den ESP-01S flashen

#### Weg A: Wechsel von Tasmota (Web-OTA)
1. Öffne die Weboberfläche deines vorhandenen Tasmota-Lesekopfs.
2. Wähle **Firmware Upgrade** → **Upgrade by file upload**.
3. Lade deine (gepatchte) `lumiwatt-<lang>.bin` hoch und warte den automatischen Neustart ab.

> **Tipp:** Meldet Tasmota zu wenig freien Programmspeicher, flashe zuerst `tasmota-minimal.bin` und anschließend `lumiwatt-<lang>.bin`.

#### Weg B: USB-ESP01-Programmer (`esptool`)
1. Stecke den ESP-01S im Flash-Modus (`GPIO0` auf `GND`) in einen USB-ESP01-Programmer.
2. Flashe die Firmware mit `dout`-Modus:
   ```sh
   esptool.py --chip esp8266 --port COM3 --baud 115200 write_flash -fm dout 0x00000 lumiwatt-de-patched.bin
   ```
   *(Unter Linux/macOS den Port z. B. durch `/dev/ttyUSB0` ersetzen.)*
3. Stecke den ESP-01S wieder auf den IR-Lesekopf und versorge ihn über USB-C mit Strom.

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
# i18n-Vollständigkeit prüfen (de, en, fr, es, it)
python scripts/test_i18n.py

# Native C++-Unit-Tests (SML/D0, CRC, Config, History, UTC)
pio test -e native

# Alle 5 Sprach-Firmwares und den 2-Stufen-Updater bauen
pio run -e esp01s_de -e esp01s_en -e esp01s_fr -e esp01s_es -e esp01s_it -e esp01s_updater

# 1-MB-Flash-Budget und WLAN-Patcher prüfen
python scripts/check_sizes.py
python scripts/test_patcher.py
```

## Ziel-Hardware

- **ESP-01S** (ESP8266EX, 1 MB Flash, gesteckt)
- **IR Lese-Schreib-Kopf** (Volkszähler-kompatibel, RX `GPIO3` / TX `GPIO1` mit Schmitt-Trigger, USB-C nur zur Stromversorgung)
- **Referenzzähler #1:** **Iskra MT631-D1A52 (2023)** (SML 1.04, 9600 8N1) — erweiterbar durch deklarative Zählerprofile

## Roadmap

1. **Meilenstein 1:** PlatformIO-Setup, Flash-Storage (Config & History), `.bin`-WLAN-Patcher + Fallback-AP, SML-Parser für Iskra MT631, Basis-Logging.
2. **Meilenstein 2:** REST-API, statisches Frontend mit browserseitigen 24h-Diagrammen, 15-min-Ringpuffer + stündliche Sicherung, Web-Log & IR-Raw-Capture.
3. **Meilenstein 3:** MQTT (optionales TLS), Home Assistant Auto-Discovery, Zählerprofile & IR-PIN-Assistent.
4. **Meilenstein 4:** 2-Stufen-OTA-Updater, GitHub-Actions-Release-Workflow (`releases`-Branch), Factory/Power-Cycle-Reset & Dokumentation.

## Dokumentation

- [Konzept v3 (docs/concept/conzept_v.3.md)](docs/concept/conzept_v.3.md)
- [ADR-0001: Projekt-, Architektur- und Qualitätsstandards (docs/adr/ADR-0001-projektstandards.md)](docs/adr/ADR-0001-projektstandards.md)
