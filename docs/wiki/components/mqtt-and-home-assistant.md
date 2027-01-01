---
type: Component
title: "MQTT & Home Assistant"
description: MQTT-Client mit Home Assistant Auto-Discovery und optionaler dynamischer BearSSL-TLS-Allokation.
resource: ../../../src/net/mqtt_ha.h
tags: [component, mqtt, home-assistant, tls, bearssl]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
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
- **Home Assistant Auto-Discovery:** Veröffentlicht Sensoren mit konfigurierbarem Prefix (Standard `homeassistant`) sowie `device_class` (`energy` / `power`), `state_class` (`total_increasing` / `measurement`) und Einheiten für das HA Energy Dashboard.[^concept-v3]
- **Konfiguration & Sicherheit:** Zugangsdaten, Base-Topic, Intervall, Retain, LWT und optional CA-Zertifikat/Fingerprint liegen in [Konfiguration & Provisioning](/components/config-and-provisioning.md) und werden über `GET /api/config` niemals im Klartext ausgegeben.

[^mqtt-h]: MqttHaClient Header
[^hardware-h]: Hardware- und Feature-Flags
[^concept-v3]: LumiWatt Konzept v3
