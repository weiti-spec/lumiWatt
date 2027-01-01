---
type: Reference
title: Exit-Code-Attester
description: Deterministisches Prüfskript zur Verifikation von Skript-SHA-256 und Exit-Code eines Receipts.
resource: ./check_exit_code.py
tags: [reference, attester, python, verification]
status: stable
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: attester-py
    resource: ./check_exit_code.py
    title: check_exit_code.py
    author: antigravity/gemini
    last_modified: 2027-01-01T00:50:00Z
---

# Vertrag

`check_exit_code.py` ist ein rein deterministischer (ohne LLM) stdlib-Python-Attester für Receipts des [Python-Check-Executors](/references/skills/run-python-check.md).[^attester-py]

## Geprüfte Kriterien

1. **Pflichtfelder:** `command`, `script_path`, `sha256_script`, `exit_code`, `stdout` sind im Receipt vorhanden.[^attester-py]
2. **Provenienz:** Der SHA-256-Hash der realen Skriptdatei (`--script`) stimmt exakt mit `receipt.sha256_script` überein.[^attester-py]
3. **Ergebnis (Fidelity):** `receipt.exit_code` ist `0` (Integer, nicht Bool).[^attester-py]

## Rückgabe

Gibt ein JSON-Verdict `{ "attested": true|false, "checks": { ... } }` auf `stdout` aus und beendet sich mit Exit-Code `0` (bestanden) oder `1` (fehlgeschlagen).[^attester-py]

[^attester-py]: check_exit_code.py
