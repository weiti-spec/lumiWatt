---
type: Attested Computation
title: i18n-Vollständigkeit
description: Prüft, ob alle fünf Sprachpakete (de, en, fr, es, it) identische, nicht-leere Keys enthalten.
tags: [computation, i18n, ci, adr-0001]
status: stable
runtime: python
parameters: []
computation: ../../../scripts/test_i18n.py
executor:
  resource: /references/skills/run-python-check.md
  receipt: [command, script_path, sha256_script, exit_code, stdout]
attester:
  resource: /references/attesters/check_exit_code.py
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: test-i18n
    resource: ../../../scripts/test_i18n.py
    title: scripts/test_i18n.py
    author: process:repo
    last_modified: 2026-12-31T20:07:30Z
---

# Zweck

Sichert die Mehrsprachigkeitspflicht aus [ADR-0001](/decisions/adr-0001-project-standards.md) für [Web-UI & REST-API](/components/web-ui-and-api.md) sowie das [Playbook: Neues Zählerprofil hinzufügen](/playbooks/add-meter-profile.md) ab.[^test-i18n]

Verwendung: [Python-Check-Executor](/references/skills/run-python-check.md) und [Exit-Code-Attester](/references/attesters/exit-code-attester.md).

[^test-i18n]: scripts/test_i18n.py
