---
type: Architecture
title: "2-Stufen-OTA & Release-Workflow"
description: Einstellungserhaltende Firmware-Updates über lumiwatt-updater.bin und Releases direkt im main-Branch.
resource: ../../../src/net/ota_manager.h
tags: [architecture, ota, updater, release, ci, semver]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: ota-h
    resource: ../../../src/net/ota_manager.h
    title: OtaManager Header
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: config-h
    resource: ../../../src/core/config.h
    title: Default-OTA-URLs und Handoff-Felder in config.h
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: check-version
    resource: ../../../scripts/check_version.py
    title: SemVer-Versionswächter
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: release-yml
    resource: ../../../.github/workflows/release.yml
    title: GitHub Actions Release-Workflow
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
  - id: ci-yml
    resource: ../../../.github/workflows/ci.yml
    title: GitHub Actions CI-Workflow
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# 2-Stufen-OTA (1-MB-Geräte)

Da auf 1 MB Flash keine zwei vollständigen Haupt-Firmwares gleichzeitig nebeneinander liegen, nutzt LumiWatt bei Bedarf ein **sprachneutrales** `lumiwatt-updater.bin` (~418 KB im Release `v0.1.2`) für den 2-Stufen-Update-Ablauf (vgl. [Flash-Layout](/architecture/flash-layout.md)).[^ota-h]

- **Manifest-URL (ohne HTTP-Redirect):** `https://raw.githubusercontent.com/weiti-spec/lumiWatt/main/.release/latest.json`[^config-h]
- **Base-URL:** `https://raw.githubusercontent.com/weiti-spec/lumiWatt/main/.release/`[^config-h]
- **Handoff-Felder in `ConfigData`:** `otaPending`, `otaPendingPath`, `otaPendingSha256`, `otaPendingSize`, `otaTargetLang`.[^config-h]
- **Verlustfreier Sprachwechsel:** Nutzer können eine andere Zielsprache (`de, en, fr, es, it`) installieren; Config- und History-Sektoren bleiben unberührt.
- **512-KB-Geräte:** OTA ist per `LUMIWATT_ENABLE_OTA=0` deaktiviert (siehe [ESP-01-Varianten](/hardware/esp01-variants.md)).

# Release-Layout & CI/CD

Releases liegen direkt im **`main`-Branch** unter `.release/<version>/` (ältere Versionen bleiben archiviert) zusammen mit `.release/latest.json`.[^release-yml] Nach dem Publish wird der Legacy-Branch `releases` für ältere `v0.1.0`-Geräte per Fast-Forward nachgezogen.[^release-yml]

## Versionswächter (`scripts/check_version.py`)

Jede Änderung unter einem der folgenden Pfade **muss** mit einer streng höheren SemVer-Version (`LUMIWATT_VERSION`) in `platformio.ini` einhergehen:[^check-version]
- `src/`
- `updater/`
- `ld/`
- `platformio.ini`
- `scripts/build_web.py`

Beide Workflows (`.github/workflows/ci.yml` und `.github/workflows/release.yml`) führen Versionsprüfung, `test_version.py`, `test_i18n.py`, native Tests, Builds aller fünf Sprach-Binaries + Updater, `check_sizes.py` und `test_patcher.py` aus.[^ci-yml][^release-yml] Der konkrete Release-Ablauf ist im [Playbook: Release & Flashen](/playbooks/release-and-flash.md) beschrieben.

[^ota-h]: OtaManager Header
[^config-h]: Default-OTA-URLs und Handoff-Felder in config.h
[^check-version]: SemVer-Versionswächter
[^release-yml]: GitHub Actions Release-Workflow
[^ci-yml]: GitHub Actions CI-Workflow
