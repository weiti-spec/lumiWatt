---
type: API
title: "Web-UI & REST-API"
description: Zero-Graphics-SPA mit browserseitigem HTML5-Canvas, 5-Sprachen-Builds und REST-Endpunkten.
resource: ../../../src/net/web_server.cpp
tags: [api, web-ui, rest, i18n, spa, captive-portal]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: web-cpp
    resource: ../../../src/net/web_server.cpp
    title: WebServerApp Routen und Implementierung
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Zero-Graphics-Weboberfläche

- Statische, gzip-komprimierte SPA aus `src/web/` (`index.html`, `app.js`, `app.css`), per `scripts/build_web.py` in `src/web/generated/web_assets.h` eingebettet und mit `ETag` (`If-None-Match` → `304`) ausgeliefert.[^web-cpp]
- Der ESP erzeugt keinerlei Grafiken oder SVGs; alle 24h-Diagramme werden clientseitig per HTML5 `<canvas>` gezeichnet.[^concept-v3]
- **Mehrsprachigkeit:** Alle fünf Sprachpakete (`de, en, fr, es, it`) werden vollständig gepflegt (geprüft durch [i18n-Vollständigkeit](/computations/i18n-completeness.md)); jeder Build bettet genau eine Sprache (`-DLUMIWATT_LANG`) ein. Fehler werden ausschließlich als sprachneutrale `errorKey`-Strings geliefert (`{"ok":false,"errorKey":"..."}`).[^web-cpp]

# REST-API-Endpunkte (`src/net/web_server.cpp`)

| Methode & Pfad | Zweck |
| :--- | :--- |
| `GET /` | SPA mit `ETag`-Caching ausliefern[^web-cpp] |
| `GET /api/status` | Gerätename, `lang`, UTC-ISO-8601-Zeitstempel (`null` + `uptimeSec` ohne Sync), Live-Werte, Status[^web-cpp][^concept-v3] |
| `GET /api/history` | 24h-Verlauf (96 × 15 min) aus [History-Storage](/components/history-storage.md)[^web-cpp] |
| `GET /api/logs` | RAM-Ringpuffer-Logs und Reboot-Grund aus [Diagnose & Logging](/components/diagnostics-and-logging.md)[^web-cpp] |
| `GET /api/debug/ir-raw` | 5-Sekunden-IR-Raw-Capture (Hex/ASCII)[^web-cpp] |
| `GET /api/wifi/scan` | WLAN-Scan für die Einrichtung[^web-cpp] |
| `GET / POST /api/config` | Konfiguration lesen (ohne Klartext-Passwörter) und validiert speichern[^web-cpp] |
| `POST /api/pin/send` | 4-stellige Zähler-PIN nicht-blockierend per IR senden[^web-cpp] |
| `POST /api/system/time` | Fallback-UTC-Zeitabgleich vom Browser bei fehlendem NTP[^web-cpp] |
| `POST /api/system/reset` | Zweistufiger Factory Reset oder Neustart[^web-cpp] |
| `POST /api/system/ota` | JSON-OTA-Prüfung/Installation oder `.bin`-Upload (vgl. [OTA & Release](/architecture/ota-and-release.md))[^web-cpp] |
| `GET /generate_204`, `GET /hotspot-detect.html` | Captive-Portal-Probe-Endpunkte im Backup-AP[^web-cpp] |

> **Erweiterung gegenüber Rohquelle (`conzept_v.3.md`):** `GET /api/wifi/scan`, `POST /api/system/time` sowie die Captive-Portal-Probe-Endpunkte `/generate_204` und `/hotspot-detect.html` sind über die ursprüngliche Tabelle in `conzept_v.3.md` hinaus im Code implementiert.[^web-cpp][^concept-v3]

[^web-cpp]: WebServerApp Routen und Implementierung
[^concept-v3]: LumiWatt Konzept v3
