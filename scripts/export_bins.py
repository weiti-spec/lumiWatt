#!/usr/bin/env python3
"""Export built PlatformIO firmware.bin files into dist/<tag>/ with release names and latest.json."""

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


def main() -> int:
    parser = argparse.ArgumentParser(description="Export LumiWatt .bin files to dist/<tag>/")
    parser.add_argument("--tag", default="v0.1.0", help="Release tag (default: v0.1.0)")
    args = parser.parse_args()

    tag = args.tag
    ver = tag.lstrip("v")
    out_root = ROOT / "dist"
    ver_dir = out_root / tag
    ver_dir.mkdir(parents=True, exist_ok=True)

    def copy_bin(env_name: str, dst_name: str) -> dict:
        src = BUILD_DIR / env_name / "firmware.bin"
        if not src.exists():
            raise FileNotFoundError(f"Missing build output: {src}")
        dst = ver_dir / dst_name
        shutil.copy2(src, dst)
        data = dst.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        print(f"{dst.relative_to(ROOT)}  {len(data):>7} B  sha256={sha}")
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
    print(f"{manifest_path.relative_to(ROOT)} generated.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
