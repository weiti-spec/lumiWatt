---
type: Attested Computation
title: Wiki-Konformität (OKF v0.2)
description: Prüft docs/wiki/ auf OKF-v0.2-Frontmatter, reservierte Dateien, Links, Fußnoten, log.md-Reihenfolge und Waisen-Seiten.
tags: [computation, wiki, okf, lint, ci]
status: stable
runtime: python
parameters:
  - { name: bundle, type: string, required: false }
computation: ../../../scripts/validate_wiki.py
executor:
  resource: /references/skills/run-python-check.md
  receipt: [command, script_path, sha256_script, exit_code, stdout]
attester:
  resource: /references/attesters/check_exit_code.py
generated: { by: antigravity/gemini, at: 2027-01-01T00:50:00Z }
sources:
  - id: validate-wiki
    resource: ../../../scripts/validate_wiki.py
    title: scripts/validate_wiki.py
    author: antigravity/gemini
    last_modified: 2027-01-01T00:50:00Z
---

# Zweck

Führt den automatisierten Lint-Check für das gesamte OKF-v0.2-Wissens-Bundle aus, wie in `AGENTS.md` definiert.[^validate-wiki]

Verwendung: [Python-Check-Executor](/references/skills/run-python-check.md) und [Exit-Code-Attester](/references/attesters/exit-code-attester.md).

[^validate-wiki]: scripts/validate_wiki.py
