#!/usr/bin/env python3
"""Deterministic OKF v0.2 attester for Python check receipts (stdlib-only)."""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

REQUIRED_FIELDS = ("command", "script_path", "sha256_script", "exit_code", "stdout")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest().lower()


def attest(script_path: Path, receipt: dict) -> tuple[bool, dict]:
    checks: dict[str, bool | str] = {}

    missing = [field for field in REQUIRED_FIELDS if field not in receipt]
    checks["required_fields_present"] = len(missing) == 0
    if missing:
        checks["missing_fields"] = ",".join(missing)

    if not script_path.is_file():
        checks["script_exists"] = False
        checks["sha256_matches"] = False
    else:
        checks["script_exists"] = True
        actual_hash = sha256_file(script_path)
        claimed_hash = str(receipt.get("sha256_script", "")).strip().lower()
        checks["sha256_matches"] = actual_hash == claimed_hash

    exit_code = receipt.get("exit_code")
    checks["exit_code_zero"] = isinstance(exit_code, int) and not isinstance(exit_code, bool) and exit_code == 0

    attested = bool(
        checks["required_fields_present"]
        and checks["script_exists"]
        and checks["sha256_matches"]
        and checks["exit_code_zero"]
    )
    return attested, checks


def main() -> int:
    parser = argparse.ArgumentParser(description="Attest a Python check execution receipt")
    parser.add_argument("--script", required=True, help="Path to the sanctioned script file")
    parser.add_argument("--receipt", default="-", help="Path to receipt JSON file (default: stdin)")
    args = parser.parse_args()

    try:
        raw = sys.stdin.read() if args.receipt == "-" else Path(args.receipt).read_text(encoding="utf-8")
        receipt = json.loads(raw)
    except (OSError, json.JSONDecodeError) as exc:
        print(json.dumps({"attested": False, "error": str(exc)}, indent=2))
        return 1

    if not isinstance(receipt, dict):
        print(json.dumps({"attested": False, "error": "Receipt must be a JSON object"}, indent=2))
        return 1

    attested, checks = attest(Path(args.script), receipt)
    print(json.dumps({"attested": attested, "checks": checks}, indent=2))
    return 0 if attested else 1


if __name__ == "__main__":
    sys.exit(main())
