# LumiWatt

Schlanke, spezialisierte Open-Source-Firmware für IR-Stromzähler-Leseköpfe auf Basis des **ESP-01S (1 MB Flash)**.

LumiWatt ersetzt umständliche Tasmota-SML-Skripte durch eine übersichtliche Plug-&-Play-Lösung mit lokaler Weboberfläche, 24h-Verlauf und direkter Home-Assistant-Integration.

> **Status:** Konzeptphase — das vollständige Architektur- und Funktionskonzept liegt unter [docs/concept/conzept_v.3.md](docs/concept/conzept_v.3.md).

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
