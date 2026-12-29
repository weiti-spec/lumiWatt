#!/usr/bin/env python3
"""Verify all five i18n language packs (de, en, fr, es, it) for completeness and key coverage."""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
I18N_DIR = ROOT / "src" / "web" / "i18n"
LANGS = ("de", "en", "fr", "es", "it")


def main() -> int:
    bundles = {}
    for lang in LANGS:
        p = I18N_DIR / f"{lang}.json"
        if not p.exists():
            print(f"FAIL: missing {p}")
            return 1
        data = json.loads(p.read_text(encoding="utf-8"))
        empty = [k for k, v in data.items() if not isinstance(v, str) or not v.strip()]
        if empty:
            print(f"FAIL: empty values in {lang}.json: {empty}")
            return 1
        bundles[lang] = data

    base = set(bundles["en"].keys())
    for lang in LANGS:
        keys = set(bundles[lang].keys())
        missing = sorted(base - keys)
        extra = sorted(keys - base)
        if missing or extra:
            print(f"FAIL: {lang}.json mismatch missing={missing} extra={extra}")
            return 1

    # Verify all data-i18n keys in index.html exist
    html = (ROOT / "src" / "web" / "index.html").read_text(encoding="utf-8")
    html_keys = set(re.findall(r'data-i18n="([^"]+)"', html))
    missing_html = sorted(html_keys - base)
    if missing_html:
        print(f"FAIL: index.html references missing i18n keys: {missing_html}")
        return 1

    # Verify all errorKey() strings in src/core/error_codes.h exist
    err_hdr = (ROOT / "src" / "core" / "error_codes.h").read_text(encoding="utf-8")
    err_keys = set(re.findall(r'return\s+"([^"]+)"', err_hdr))
    missing_err = sorted(err_keys - base)
    if missing_err:
        print(f"FAIL: error_codes.h references missing i18n keys: {missing_err}")
        return 1

    print(f"OK: i18n verified ({len(LANGS)} languages, {len(base)} keys each, 0 missing/empty)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
