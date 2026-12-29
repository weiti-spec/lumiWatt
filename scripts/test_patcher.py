#!/usr/bin/env python3
"""Smoke-test tools/patch_wifi.py against the real built esp01s_de firmware.bin."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_BIN = ROOT / ".pio" / "build" / "esp01s_de" / "firmware.bin"
PATCHER = ROOT / "tools" / "patch_wifi.py"


def main() -> int:
    if not SRC_BIN.exists():
        print(f"FAIL: build {SRC_BIN} first")
        return 1

    with tempfile.TemporaryDirectory() as tmp:
        out_bin = Path(tmp) / "lumiwatt-de-patched.bin"
        subprocess.run(
            [sys.executable, str(PATCHER), str(SRC_BIN),
             "--ssid", "TestWLAN", "--password", "SuperSecret123",
             "--name", "Kellerzaehler", "--output", str(out_bin)],
            check=True,
        )
        res = subprocess.run(
            [sys.executable, str(PATCHER), str(out_bin), "--verify"],
            check=True, capture_output=True, text=True,
        )
        print(res.stdout.strip())
        if "'block_crc_ok': True" not in res.stdout:
            print("FAIL: block CRC32 verification failed")
            return 1
        if "'ssid': 'TestWLAN'" not in res.stdout:
            print("FAIL: patched SSID mismatch")
            return 1
        if "'device_name': 'Kellerzaehler'" not in res.stdout:
            print("FAIL: patched device name mismatch")
            return 1
    print("OK: patch_wifi.py verified against real esp01s_de firmware.bin")
    return 0


if __name__ == "__main__":
    sys.exit(main())
