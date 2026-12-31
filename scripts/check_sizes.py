#!/usr/bin/env python3
"""Verify Flash budget for all 5 language builds, shared updater, and optional ESP-01 targets."""

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build"
LANGS = ("de", "en", "fr", "es", "it")
MAGIC = b"LUMIWATT_WIFI_V2"

MAX_MAIN_BYTES = 600 * 1024
MAX_UPDATER_BYTES = 440 * 1024
MAX_COMBINED_BYTES = 984 * 1024  # 0x001000 - 0x0F6FFF
MAX_512K_BYTES = 472 * 1024      # 0x001000 - 0x076FFF (483328 bytes)

OPTIONAL_1M_PREFIXES = ("esp01_1m", "esp01m")
OPTIONAL_512K_PREFIX = "esp01_512k"


def _check_1m_bin(env_name: str, bin_path: Path, updater_size: int) -> bool:
    data = bin_path.read_bytes()
    size = len(data)
    has_magic = MAGIC in data
    combined = size + updater_size
    ok = has_magic and combined <= MAX_COMBINED_BYTES and size <= MAX_MAIN_BYTES
    status = "OK" if ok else "FAIL"
    print(
        f"{env_name:<15}: {size:>7} bytes ({size / 1024:.1f} KB) "
        f"| magic={has_magic} | +updater={combined / 1024:.1f} KB [{status}]"
    )
    return ok


def _check_512k_bin(env_name: str, bin_path: Path) -> bool:
    data = bin_path.read_bytes()
    size = len(data)
    has_magic = MAGIC in data
    ok = has_magic and size <= MAX_512K_BYTES
    status = "OK" if ok else "FAIL"
    print(
        f"{env_name:<15}: {size:>7} bytes ({size / 1024:.1f} KB) "
        f"| magic={has_magic} | max=472.0 KB [{status}]"
    )
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify LumiWatt Flash budgets")
    parser.add_argument(
        "--require-esp01",
        action="store_true",
        help="Fail if optional ESP-01 builds (esp01_512k_*, esp01_1m_*, esp01m_*) are missing",
    )
    args = parser.parse_args()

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
        env_name = f"esp01s_{lang}"
        bin_path = BUILD_DIR / env_name / "firmware.bin"
        if not bin_path.exists():
            print(f"FAIL: missing {bin_path}")
            return 1
        if not _check_1m_bin(env_name, bin_path, updater_size):
            failed = True

    # Optional local 1 MB ESP-01 variants (esp01_1m_*, esp01m_*)
    for prefix in OPTIONAL_1M_PREFIXES:
        for lang in LANGS:
            env_name = f"{prefix}_{lang}"
            bin_path = BUILD_DIR / env_name / "firmware.bin"
            if bin_path.exists():
                if not _check_1m_bin(env_name, bin_path, updater_size):
                    failed = True
            elif args.require_esp01:
                print(f"FAIL: missing {bin_path}")
                failed = True

    # Optional local 512 KB ESP-01 Classic builds (esp01_512k_*)
    for lang in LANGS:
        env_name = f"{OPTIONAL_512K_PREFIX}_{lang}"
        bin_path = BUILD_DIR / env_name / "firmware.bin"
        if bin_path.exists():
            if not _check_512k_bin(env_name, bin_path):
                failed = True
        elif args.require_esp01:
            print(f"FAIL: missing {bin_path}")
            failed = True

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
