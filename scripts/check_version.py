#!/usr/bin/env python3
"""Enforce that new LumiWatt firmware always uses a new SemVer version."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLATFORMIO_INI = ROOT / "platformio.ini"
LATEST_JSON = ROOT / ".release" / "latest.json"
FIRMWARE_PATHS = ("src/", "updater/", "ld/", "platformio.ini", "scripts/build_web.py")

SEMVER_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)$")
VERSION_FLAG_RE = re.compile(r'-DLUMIWATT_VERSION=\\"([^\\"]+)\\"')


def parse_semver(version: str) -> tuple[int, int, int]:
    match = SEMVER_RE.fullmatch(version.strip())
    if not match:
        raise ValueError(f"Invalid SemVer version '{version}' (expected X.Y.Z)")
    return int(match.group(1)), int(match.group(2)), int(match.group(3))


def read_platformio_version(ini_path: Path = PLATFORMIO_INI) -> str:
    text = ini_path.read_text(encoding="utf-8")
    matches = VERSION_FLAG_RE.findall(text)
    if not matches:
        raise ValueError(f"No -DLUMIWATT_VERSION flag found in {ini_path}")
    unique = sorted(set(matches))
    if len(unique) != 1:
        raise ValueError(
            f"Inconsistent LUMIWATT_VERSION values in {ini_path}: {', '.join(unique)}"
        )
    version = unique[0]
    parse_semver(version)
    return version


def read_latest_release_version(manifest_path: Path = LATEST_JSON) -> str | None:
    if not manifest_path.exists():
        return None
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    version = data.get("version")
    if not isinstance(version, str) or not version.strip():
        return None
    parse_semver(version)
    return version.strip()


def _run_git(args: list[str], cwd: Path = ROOT) -> str:
    res = subprocess.run(
        ["git", *args],
        cwd=str(cwd),
        capture_output=True,
        text=True,
        check=True,
    )
    return res.stdout


def get_release_base_commit(tag: str, cwd: Path = ROOT) -> str | None:
    out = _run_git(["log", "-n", "1", "--format=%H", "--", f".release/{tag}"], cwd=cwd).strip()
    return out or None


def has_firmware_changes_since(base_commit: str, cwd: Path = ROOT) -> list[str]:
    diff_out = _run_git(
        ["diff", "--name-only", base_commit, "--", *FIRMWARE_PATHS],
        cwd=cwd,
    )
    status_out = _run_git(
        ["status", "--porcelain", "--untracked-files=all", "--", *FIRMWARE_PATHS],
        cwd=cwd,
    )
    changed: list[str] = []
    for line in diff_out.splitlines():
        path = line.strip()
        if path and path not in changed:
            changed.append(path)
    for line in status_out.splitlines():
        if line.startswith("?? "):
            path = line[3:].strip()
            if path and path not in changed:
                changed.append(path)
    return changed


def write_github_output(path: str | None, *, should_release: bool, tag: str, version: str) -> None:
    if not path:
        return
    with open(path, "a", encoding="utf-8") as fh:
        fh.write(f"should_release={'true' if should_release else 'false'}\n")
        fh.write(f"tag={tag}\n")
        fh.write(f"version={version}\n")


def evaluate(
    *,
    mode: str,
    tag_arg: str = "",
    allow_skip: bool = False,
    root: Path = ROOT,
    github_output: str | None = None,
) -> int:
    try:
        version = read_platformio_version(root / "platformio.ini")
    except (OSError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1

    tag = f"v{version}"
    if mode == "release" and tag_arg and tag_arg != tag:
        print(
            f"ERROR: Tag '{tag_arg}' does not match LUMIWATT_VERSION '{version}' "
            f"(expected '{tag}'). Update platformio.ini first.",
            file=sys.stderr,
        )
        return 1

    ver_dir = root / ".release" / tag
    already_released = ver_dir.is_dir() and any(ver_dir.glob("*.bin"))

    try:
        latest_ver = read_latest_release_version(root / ".release" / "latest.json")
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"ERROR: Failed to parse .release/latest.json: {exc}", file=sys.stderr)
        return 1

    if already_released:
        if mode == "release" and not allow_skip:
            print(
                f"ERROR: Release {tag} already exists in .release/{tag}/. "
                "New firmware must use a new version in platformio.ini.",
                file=sys.stderr,
            )
            return 1

        base_commit = get_release_base_commit(tag, cwd=root)
        if not base_commit:
            print(
                f"ERROR: .release/{tag}/ exists locally without a git commit history. "
                "Cannot verify whether firmware changed; bump LUMIWATT_VERSION in platformio.ini.",
                file=sys.stderr,
            )
            return 1

        changed = has_firmware_changes_since(base_commit, cwd=root)
        if changed:
            print(
                f"ERROR: Firmware files changed after {tag} was already released! "
                "Bump LUMIWATT_VERSION in platformio.ini before publishing.\n"
                "Changed files:\n  - " + "\n  - ".join(changed),
                file=sys.stderr,
            )
            return 1

        print(f"OK: {tag} is already released and no firmware files changed since {base_commit[:7]}.")
        write_github_output(github_output, should_release=False, tag=tag, version=version)
        return 0

    if latest_ver is not None and parse_semver(version) <= parse_semver(latest_ver):
        print(
            f"ERROR: LUMIWATT_VERSION '{version}' must be strictly greater than "
            f"latest released version '{latest_ver}' in .release/latest.json.",
            file=sys.stderr,
        )
        return 1

    print(f"OK: Version {version} ({tag}) is new and ready to release.")
    write_github_output(github_output, should_release=True, tag=tag, version=version)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify LumiWatt firmware version rules")
    parser.add_argument("--mode", choices=("ci", "release"), required=True)
    parser.add_argument("--tag", default="", help="Git tag name to validate (release mode)")
    parser.add_argument(
        "--allow-skip",
        action="store_true",
        help="In release mode, exit 0 with should_release=false if already released and unchanged",
    )
    parser.add_argument("--github-output", default="", help="Path to $GITHUB_OUTPUT file")
    args = parser.parse_args()

    return evaluate(
        mode=args.mode,
        tag_arg=args.tag,
        allow_skip=args.allow_skip,
        root=ROOT,
        github_output=args.github_output or None,
    )


if __name__ == "__main__":
    sys.exit(main())
