---
type: Component
title: "MQTT & Home Assistant"
description: MQTT-Client mit Home Assistant Auto-Discovery und optionaler dynamischer BearSSL-TLS-Allokation.
resource: ../../../src/net/mqtt_ha.h
tags: [component, mqtt, home-assistant, tls, bearssl]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T23:20:00Z }
sources:
  - id: mqtt-h
    resource: ../../../src/net/mqtt_ha.h
    title: MqttHaClient Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: hardware-h
    resource: ../../../src/core/hardware.h
    title: Hardware- und Feature-Flags
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# Architektur (`MqttHaClient`)

`MqttHaClient` basiert auf `PubSubClient` und kapselt sowohl Klartext-MQTT als auch optionales TLS.[^mqtt-h]

- **Dynamische TLS-Allokation:** Ist TLS deaktiviert, wird nur der statische `WiFiClient plainClient_` verwendet (`0 KB` BearSSL-RAM im Dauerbetrieb). Erst bei aktiviertem TLS werden `BearSSL::WiFiClientSecure*` und `BearSSL::X509List*` dynamisch angelegt und beim Abschalten wieder freigegeben (`releaseTls()`).[^mqtt-h][^concept-v3]
- **512-KB-Builds:** Mit `LUMIWATT_ENABLE_TLS=0` wird BearSSL vollständig aus dem Build entfernt; `isTlsActive()` liefert immer `false` (siehe [ESP-01-Varianten](/hardware/esp01-variants.md)).[^hardware-h][^mqtt-h]
- **Home Assistant Auto-Discovery:** Veröffentlicht Sensoren (`power`, `import`, `export` sowie den Diagnosesensor `rssi` / WLAN-Signalstärke) mit konfigurierbarem Prefix (Standard `homeassistant`), `device_class`, `state_class`, `suggested_display_precision` (`0` W / `3` kWh), `expire_after` (`clamp(3 × mqttIntervalSec, 60, 10800)` s) und `device.configuration_url` (`http://<ip>/`). Die Templates prüfen `is number`, damit fehlende Werte keine HA-Warnungen auslösen. Wird `hideExportInUi` aktiviert, löscht LumiWatt einen eventuell retained Export-Sensor per leerer Retained-Nachricht (`""`). `discoveryPublished_` wird nur dann `true`, wenn alle Publishes erfolgreich waren (`1024`-Byte-`PubSubClient`-Puffer).[^concept-v3]
- **HA-Birth-Subscription & sauberes Offline-Verhalten:** Nach dem Verbinden abonniert `MqttHaClient` `<prefix>/status`. Empfängt es `"online"` (z. B. nach einem Home-Assistant-Neustart), werden LWT-`"online"`, Discovery und aktueller State in `loop()` neu gesendet. Beim Abschalten von MQTT oder Konfigurationswechsel wird vor `disconnect()` aktiv `"offline"` (retained) publiziert.[^mqtt-h]
- **Kein initiales `null`-State:** `publishState()` lässt ungelesene Messwerte weg und setzt `retain` nur bei `validFrames > 0`, sodass ein früher Verbindungsaufbau keine bereits gespeicherten Zählerstände überschreibt.[^mqtt-h]
- **Spezifische Fehlercodes (`mapMqttRcToError`):** `PubSubClient::state()` wird auf `mqtt.error.bad_credentials` (`rc=4`), `mqtt.error.unauthorized` (`rc=5`), `mqtt.error.broker_unreachable` (`rc=-4/-2/3`) oder `mqtt.error.connect_failed` abgebildet und in `GET /api/status` sowie `POST /api/ha/connect` zurückgegeben.[^mqtt-h]
- **1-Klick-Verbindung (`POST /api/ha/connect`):** In der zusammengeführten Karte „MQTT & Home Assistant“ speichert „Speichern & verbinden“ alle MQTT-/HA-/TLS-Felder (bei leerem Host automatisch `homeassistant.local`, Port `1883`), aktiviert Auto-Discovery und baut über `connectNow()` sofort die Verbindung inkl. Discovery-Publish auf. Der My-HA-Link zeigt auf `redirect/integration/?domain=mqtt`.
- **Manuelle YAML-Vorlage (eingeklappt):** Unter `<details>` steht eine schreibgeschützte, automatisch erzeugte `configuration.yaml`-Vorlage (MQTT mit `_manual_*`-`unique_id` gegen Kollisionen oder REST-API) inkl. `.yaml`-Download und HTTP-kompatiblem Kopier-Fallback.
- **Sendeintervall (`mqttIntervalSec`):** Ab `v0.2.0` beträgt der Standardwert **2 s** (vorher `10 s`). In der Weboberfläche stehen sinnvolle Voreinstellungen (`1, 2, 5, 10, 15, 30, 60, 300 s`) sowie ein benutzerdefinierter Bereich (`1–3600 s`) zur Verfügung.
- **Konfiguration & Sicherheit:** Zugangsdaten, Base-Topic, Intervall, Retain, LWT und optional CA-Zertifikat/Fingerprint liegen in [Konfiguration & Provisioning](/components/config-and-provisioning.md) und werden über `GET /api/config` niemals im Klartext ausgegeben.

[^mqtt-h]: MqttHaClient Header
[^hardware-h]: Hardware- und Feature-Flags
[^concept-v3]: LumiWatt Konzept v3
