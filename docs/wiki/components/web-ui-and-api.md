---
type: API
title: "Web-UI & REST-API"
description: Zero-Graphics-SPA für reine Live-Werte (ohne Verlaufsdiagramme), 5-Sprachen-Builds und REST-Endpunkte.
resource: ../../../src/net/web_server.cpp
tags: [api, web-ui, rest, i18n, spa, captive-portal]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T23:20:00Z }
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
- Der ESP erzeugt keinerlei Grafiken oder SVGs; seit `v0.2.0` verzichtet das Dashboard vollständig auf Verlaufsdiagramme/`<canvas>` und stellt nur aktuelle Live-Werte dar (Momentanleistung, Bezug `1.8.0`, Einspeisung `2.8.0`).[^web-cpp]
- **Schnelle Live-Aktualisierung:** Sequentielles Polling von `GET /api/status` standardmäßig jede **1 s** (umschaltbar zwischen `1 / 2 / 5 / 10 s`, gespeichert in `localStorage`, pausiert bei inaktivem Tab über `visibilitychange`).[^web-cpp]
- **Konfigurierbares MQTT-Sendeintervall:** Vorauswahl (`1, 2, 5, 10, 15, 30, 60, 300 s`) sowie benutzerdefiniert `1–3600 s` (siehe [MQTT & Home Assistant](/components/mqtt-and-home-assistant.md)).[^web-cpp]
- **Optionaler Web-UI-PIN-Schutz:** Bei aktivierter Web-PIN (`webPinEnabled = 1`, Standard `0` / aus, Standard-PIN `123456`) schützen serverseitige Session-Tokens (`X-LumiWatt-Token`) sämtliche geschützten `/api/*`-Endpunkte inkl. OTA-Upload. Nach 5 Fehlversuchen greift eine 30-Sekunden-Sperre (`HTTP 429`, `auth.error.locked`).[^web-cpp]
- **Zusammengeführte Karte „MQTT & Home Assistant“:** Alle MQTT-, TLS- und Home-Assistant-Felder liegen in einer Karte mit Status-Badge (`HA verbunden · Discovery aktiv` bzw. konkreter MQTT-Fehlercode), „Speichern & verbinden“ (`POST /api/ha/connect` inkl. aller MQTT-/TLS-Optionen), Link zur HA-MQTT-Integration sowie eingeklappter schreibgeschützter YAML-Vorlage (MQTT mit `_manual_*`-IDs oder REST, `.yaml`-Download und HTTP-Copy-Fallback ohne HTTPS-Zwang).[^web-cpp]
- **Mehrsprachigkeit:** Alle fünf Sprachpakete (`de, en, fr, es, it`) werden vollständig gepflegt (geprüft durch [i18n-Vollständigkeit](/computations/i18n-completeness.md)); jeder Build bettet genau eine Sprache (`-DLUMIWATT_LANG`) ein. Fehler werden ausschließlich als sprachneutrale `errorKey`-Strings geliefert (`{"ok":false,"errorKey":"..."}`).[^web-cpp]

# REST-API-Endpunkte (`src/net/web_server.cpp`)

| Methode & Pfad | Zweck |
| :--- | :--- |
| `GET /` | SPA mit `ETag`-Caching ausliefern[^web-cpp] |
| `GET /api/auth/status` | Öffentlicher Sperr-/Auth-Status (`pinEnabled`, `authenticated`, `deviceName`)[^web-cpp] |
| `POST /api/auth/login` | Web-PIN prüfen (konstante Zeit, Lockout) und Session-Token ausstellen[^web-cpp] |
| `POST /api/auth/logout` | Session-Token widerrufen[^web-cpp] |
| `GET /api/status` | Gerätename, `nodeId`, `webPinEnabled`, `lang`, UTC-ISO-8601-Zeitstempel (`null` + `uptimeSec` ohne Sync), Live-Werte, `mqtt.intervalSec`, `mqtt.discoveryPublished`, `mqtt.lastRc`, `mqtt.lastErrorKey`, Status[^web-cpp][^concept-v3] |
| `GET /api/logs` | RAM-Ringpuffer-Logs und Reboot-Grund aus [Diagnose & Logging](/components/diagnostics-and-logging.md)[^web-cpp] |
| `GET /api/debug/ir-raw` | 5-Sekunden-IR-Raw-Capture (Hex/ASCII)[^web-cpp] |
| `GET /api/wifi/scan` | WLAN-Scan für die Einrichtung[^web-cpp] |
| `GET / POST /api/config` | Konfiguration lesen (ohne Klartext-Passwörter/Web-PIN) und validiert speichern[^web-cpp] |
| `POST /api/ha/connect` | Speichert alle übergebenen MQTT-/HA-/TLS-Felder, aktiviert Auto-Discovery und verbindet sofort (inkl. `mqttRc` & spezifischem `errorKey` bei Fehlschlag)[^web-cpp] |
| `POST /api/pin/send` | 4-stellige Zähler-PIN nicht-blockierend per IR senden[^web-cpp] |
| `POST /api/system/time` | Fallback-UTC-Zeitabgleich vom Browser bei fehlendem NTP[^web-cpp] |
| `POST /api/system/reset` | Zweistufiger Factory Reset oder Neustart[^web-cpp] |
| `POST /api/system/ota` | JSON-OTA-Prüfung/Installation oder `.bin`-Upload (vgl. [OTA & Release](/architecture/ota-and-release.md))[^web-cpp] |
| `GET /generate_204`, `GET /hotspot-detect.html` | Captive-Portal-Probe-Endpunkte im Backup-AP[^web-cpp] |

> **Abweichung/Erweiterung gegenüber Rohquelle (`conzept_v.3.md`):** `GET /api/history` wurde in `v0.2.0` entfernt. `GET /api/wifi/scan`, `POST /api/system/time` sowie die Captive-Portal-Probe-Endpunkte `/generate_204` und `/hotspot-detect.html` sind über die ursprüngliche Tabelle in `conzept_v.3.md` hinaus im Code implementiert.[^web-cpp][^concept-v3]

[^web-cpp]: WebServerApp Routen und Implementierung
[^concept-v3]: LumiWatt Konzept v3
