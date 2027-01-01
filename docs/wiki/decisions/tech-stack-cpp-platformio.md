---
type: Decision
title: "Tech-Stack: C++/PlatformIO & Raw-Flash"
description: Entscheidung für C++ mit PlatformIO (ESP8266 Arduino Core) statt Rust sowie eigenes 16-KB-Flash-Layout statt LittleFS.
resource: ../../raw/concept/conzept_v.3.md
tags: [decision, cpp, platformio, rust, littlefs, flash]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: concept-v3
    resource: ../../raw/concept/conzept_v.3.md
    title: LumiWatt Konzept v3
    author: human:weiti-spec
    last_modified: 2026-12-29T00:00:00Z
---

# C++ / PlatformIO statt Rust auf ESP8266

Für die ESP8266-Plattform wurde **C++ mit PlatformIO (ESP8266 Arduino Core)** gewählt:[^concept-v3]

- **WLAN-Stack:** Vollständig und langjährig erprobt (Rust `esp-hal` unterstützt nur ESP32, nicht ESP8266).[^concept-v3]
- **TLS / HTTPS / OTA:** BearSSL und `eboot`-OTA sind direkt integriert.[^concept-v3]
- **Toolchain & Flash-Kontrolle:** Standard-PlatformIO ohne gepatchten Xtensa-LLVM-Fork; feine Kontrolle über `-Os`, LTO und eigene Linker-Skripte (`ld/lumiwatt_1m.ld`, `ld/lumiwatt_512k.ld`).[^concept-v3]

Durch die [Schichtenarchitektur](/architecture/layered-architecture.md) bleibt die Kernlogik portierbar (z. B. für spätere ESP32-C3-Targets).[^concept-v3]

# Eigenes 16-KB-Flash-Layout statt LittleFS

Ein eigenes Ping-Pong-/Append-Log-Format in 16 KB ([Flash-Layout](/architecture/flash-layout.md)) spart gegenüber LittleFS (~64 KB Partition + ~30 KB Treiber-Code) rund **75 KB Programmspeicher** und garantiert stromausfallsichere Updates.[^concept-v3]

[^concept-v3]: LumiWatt Konzept v3
