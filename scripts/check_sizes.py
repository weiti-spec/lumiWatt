#!/usr/bin/env python3
"""Verify ESP-01S 1 MB Flash budget for all 5 language builds and the shared updater."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build"
LANGS = ("de", "en", "fr", "es", "it")
MAGIC = b"LUMIWATT_WIFI_V1"

MAX_MAIN_BYTES = 600 * 1024
MAX_UPDATER_BYTES = 440 * 1024
MAX_COMBINED_BYTES = 984 * 1024  # 0x001000 - 0x0F6FFF


def main() -> int:
    updater_bin = BUILD_DIR / "esp01s_updater" / "firmware.bin"
    if not updater_bin.exists():
        print(f"FAIL: missing {updater_bin}")
        return 1
    updater_size = updater_bin.stat().st_size
    print(f"esp01s_updater : {updater_size:>7} bytes ({updater_size / 1024:.1f} KB)")

    failed = False
    if updater_size > MAX_UPDATER_BYTES:
        print(f"WARN/FAIL: updater exceeds {MAX_UPDATER_BYTES} bytes")
        failed = True

    for lang in LANGS:
        bin_path = BUILD_DIR / f"esp01s_{lang}" / "firmware.bin"
        if not bin_path.exists():
            print(f"FAIL: missing {bin_path}")
            return 1
        data = bin_path.read_bytes()
        size = len(data)
        has_magic = MAGIC in data
        combined = size + updater_size
        status = "OK" if (has_magic and combined <= MAX_COMBINED_BYTES and size <= MAX_MAIN_BYTES) else "FAIL"
        if status == "FAIL":
            failed = True
        print(
            f"esp01s_{lang}      : {size:>7} bytes ({size / 1024:.1f} KB) "
            f"| magic={has_magic} | +updater={combined / 1024:.1f} KB [{status}]"
        )

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
