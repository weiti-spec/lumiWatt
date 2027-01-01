---
type: Tool
title: "WLAN-Patcher & Deployer"
description: Lokale Browser-, Server- und CLI-Werkzeuge zum Einbetten von WLAN-/IP-Daten und Flashen.
resource: ../../../tools/wifi-patcher.html
tags: [tool, provisioning, wifi-patcher, web-serial, tasmota-ota]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: readme-md
    resource: ../../../README.md
    title: LumiWatt README (Patcher & Deployer Anleitung)
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Werkzeuge unter `tools/`

Alle drei Werkzeuge bearbeiten den 168-Byte-Block [`LUMIWATT_WIFI_V2`](/components/config-and-provisioning.md) lokal auf dem Rechner des Nutzers, inklusive Neuberechnung der Block-CRC32 und ESP-Image-Prüfsumme.[^readme-md][^concept-v3]

| Datei | Zweck | Besonderheiten |
| :--- | :--- | :--- |
| `tools/wifi-patcher.html` | Lokale Web-App (5 Sprachen `de, en, fr, es, it`) | Patcht `.bin`, unterstützt USB-Stick-Speicherung (`showSaveFilePicker`), Tasmota HTTP-OTA (`POST /u2`) und Web Serial[^readme-md] |
| `tools/patcher_server.py` | Zero-Dependency Python-Helper (`http://127.0.0.1:8765`) | Ermöglicht Web Serial (erfordert `localhost`) und lokalen Tasmota-`/u2`-Proxy mit Statusprüfung[^readme-md] |
| `tools/patch_wifi.py` | Python-CLI für Automatisierung | Parameter: `--ssid`, `--password`, `--name`, optional `--ip`/`--gateway`/`--subnet`/`--dns` und `--verify`[^readme-md] |

> **Erweiterung gegenüber Rohquelle (`conzept_v.3.md`):** Das Konzept führte nur `wifi-patcher.html` und `patch_wifi.py` auf.[^concept-v3] `tools/patcher_server.py` sowie das direkte Deployment (Tasmota HTTP-OTA, Web Serial, statische IP) wurden später ergänzt.[^readme-md]

Die Anwendung beim Flashen beschreibt das [Playbook: Release & Flashen](/playbooks/release-and-flash.md).

[^readme-md]: LumiWatt README (Patcher & Deployer Anleitung)
[^concept-v3]: LumiWatt Konzept v3
