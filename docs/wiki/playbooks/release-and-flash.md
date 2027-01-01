---
type: Playbook
title: "Release & Flashen"
description: Checkliste für Firmware-Releases auf dem main-Branch und das Flashen von ESP-01-Varianten.
tags: [playbook, release, flashing, esptool, ota, semver]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: readme-md
    resource: ../../../README.md
    title: LumiWatt README
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: check-version
    resource: ../../../scripts/check_version.py
    title: SemVer-Versionswächter
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# Release vorbereiten

1. Bei Änderungen in `src/`, `updater/`, `ld/`, `platformio.ini` oder `scripts/build_web.py` die `LUMIWATT_VERSION` in `platformio.ini` streng erhöhen.[^check-version]
2. Lokale Prüfungen und Builds ausführen:[^readme-md]
   ```sh
   python scripts/check_version.py --mode ci
   python scripts/test_version.py
   python scripts/test_i18n.py
   python scripts/validate_wiki.py
   pio test -e native -e native_512k
   pio run -e esp01s_de -e esp01s_en -e esp01s_fr -e esp01s_es -e esp01s_it -e esp01s_updater
   python scripts/check_sizes.py
   python scripts/test_patcher.py
   ```
3. Push auf `main` (oder Tag `vX.Y.Z` / `workflow_dispatch`) löst `.github/workflows/release.yml` aus (vgl. [OTA & Release](/architecture/ota-and-release.md)).

# ESP-01-Modelle flashen

Alle [ESP-01-Varianten](/hardware/esp01-variants.md) werden im Flash-Modus **`dout`** an Offset **`0x00000`** geflasht.[^readme-md]

- **Komfortabel (Patcher & Deployer):** `python tools/patcher_server.py` starten (siehe [WLAN-Patcher-Tools](/components/wifi-patcher-tooling.md)) → Tasmota HTTP-OTA (`/u2`) oder Web Serial im USB-Programmer.[^readme-md]
- **CLI (`esptool`):**[^readme-md]
  ```sh
  esptool.py --chip esp8266 --port COM3 --baud 115200 write_flash -fm dout 0x00000 lumiwatt-de-patched.bin
  ```
- **Lokale 512-KB-/1-MB-/ESP-01M-Builds:** Zuerst lokal bauen (z. B. `pio run -e esp01_512k_de`), dann analog mit `-fm dout 0x00000` flashen.[^readme-md]

[^readme-md]: LumiWatt README
[^check-version]: SemVer-Versionswächter
