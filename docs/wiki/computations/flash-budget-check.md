---
type: Attested Computation
title: Flash-Budget-Prüfung
description: Prüft Größenlimits aller ESP-01S-Sprach-Builds, des Updaters und optionaler ESP-01-Varianten sowie den Provisioning-Marker.
tags: [computation, flash, budget, ci, verification]
status: stable
runtime: python
parameters:
  - { name: require_esp01, type: boolean, required: false }
computation: ../../../scripts/check_sizes.py
executor:
  resource: /references/skills/run-python-check.md
  receipt: [command, script_path, sha256_script, exit_code, stdout]
attester:
  resource: /references/attesters/check_exit_code.py
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: check-sizes
    resource: ../../../scripts/check_sizes.py
    title: scripts/check_sizes.py
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# Zweck

Verifiziert nach dem Build, dass alle Firmware-Binaries innerhalb der Grenzen des [Flash-Layouts](/architecture/flash-layout.md) liegen (`MAX_MAIN_BYTES = 600 KB`, `MAX_UPDATER_BYTES = 440 KB`, kombiniert `<= 984 KB`, 512 KB `<= 472 KB`) und den Marker `LUMIWATT_WIFI_V2` enthalten.[^check-sizes]

Verwendung: [Python-Check-Executor](/references/skills/run-python-check.md) und [Exit-Code-Attester](/references/attesters/exit-code-attester.md).

[^check-sizes]: scripts/check_sizes.py
