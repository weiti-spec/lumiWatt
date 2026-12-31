#!/usr/bin/env python3
"""Export built PlatformIO firmware.bin files into <out-dir>/<tag>/ with release names and latest.json."""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build"
LANGS = ("de", "en", "fr", "es", "it")

sys.path.insert(0, str(ROOT / "scripts"))
from check_version import read_platformio_version  # noqa: E402


def _display_path(path: Path) -> str:
    try:
        return str(path.relative_to(ROOT))
    except ValueError:
        return str(path)


def main() -> int:
    default_tag = f"v{read_platformio_version(ROOT / 'platformio.ini')}"
    parser = argparse.ArgumentParser(
        description="Export LumiWatt .bin files to <out-dir>/<tag>/"
    )
    parser.add_argument(
        "--tag",
        default=default_tag,
        help=f"Release tag (default from platformio.ini: {default_tag})",
    )
    parser.add_argument(
        "--out-dir",
        default="dist",
        help="Output directory (relative to repo root or absolute, default: dist)",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Allow overwriting an existing <out-dir>/<tag>/ directory with .bin files",
    )
    args = parser.parse_args()

    tag = args.tag
    ver = tag.lstrip("v")
    out_arg = Path(args.out_dir)
    out_root = out_arg if out_arg.is_absolute() else ROOT / out_arg
    ver_dir = out_root / tag

    if ver_dir.is_dir() and any(ver_dir.glob("*.bin")) and not args.force:
        print(
            f"ERROR: {_display_path(ver_dir)} already contains .bin files. "
            "Refusing to overwrite an existing firmware version (use --force to override).",
            file=sys.stderr,
        )
        return 1

    ver_dir.mkdir(parents=True, exist_ok=True)

    def copy_bin(env_name: str, dst_name: str) -> dict:
        src = BUILD_DIR / env_name / "firmware.bin"
        if not src.exists():
            raise FileNotFoundError(f"Missing build output: {src}")
        dst = ver_dir / dst_name
        shutil.copy2(src, dst)
        data = dst.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        print(f"{_display_path(dst)}  {len(data):>7} B  sha256={sha}")
        return {
            "path": f"{tag}/{dst_name}",
            "size": len(data),
            "sha256": sha,
        }

    updater = copy_bin("esp01s_updater", "lumiwatt-updater.bin")
    languages = {lang: copy_bin(f"esp01s_{lang}", f"lumiwatt-{lang}.bin") for lang in LANGS}

    manifest = {
        "version": ver,
        "releasedAt": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "minUpdaterVersion": "0.1.0",
        "updater": updater,
        "languages": languages,
        "releaseNotes": {
            "de": f"LumiWatt {tag}",
            "en": f"LumiWatt {tag}",
            "fr": f"LumiWatt {tag}",
            "es": f"LumiWatt {tag}",
            "it": f"LumiWatt {tag}",
        },
    }
    manifest_path = out_root / "latest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"{_display_path(manifest_path)} generated.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
