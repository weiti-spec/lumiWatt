---
type: Reference
title: Python-Check-Executor
description: Runbook zum Ausführen sanktionierter Python-Prüfskripte und Erzeugen eines OKF-Receipts.
tags: [reference, executor, python, attestation]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: attester-py
    resource: ../attesters/check_exit_code.py
    title: Deterministischer Exit-Code-Attester
    author: antigravity/gemini
    last_modified: 2027-01-01T00:50:00Z
---

# Zweck

Dieser Executor beschreibt, wie eine Python-basierte **Attested Computation** (z. B. [Flash-Budget-Prüfung](/computations/flash-budget-check.md), [i18n-Vollständigkeit](/computations/i18n-completeness.md), [Wiki-Konformität](/computations/wiki-conformance.md)) ausgeführt wird, um ein prüfbares JSON-Receipt für den [Exit-Code-Attester](/references/attesters/exit-code-attester.md) zu erzeugen.[^attester-py]

# Ausführung & Receipt-Format

1. SHA-256-Hash der sanktionierten Skriptdatei auf der Platte berechnen (unverändert, nicht umschreiben).
2. Das Skript mit den deklarierten Parametern per `python <script_path> [args...]` ausführen.
3. Receipt als JSON mit folgenden Feldern erstellen:

```json
{
  "command": "python scripts/test_i18n.py",
  "script_path": "scripts/test_i18n.py",
  "sha256_script": "<64-stelliger Hex-SHA-256>",
  "exit_code": 0,
  "stdout": "OK: i18n verified ...",
  "executed_at": "2027-01-01T00:50:00Z"
}
```

4. Receipt an `python docs/wiki/references/attesters/check_exit_code.py --script <script_path> --receipt <receipt.json>` übergeben.[^attester-py]

[^attester-py]: Deterministischer Exit-Code-Attester
