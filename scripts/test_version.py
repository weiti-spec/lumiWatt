#!/usr/bin/env python3
"""Unit tests for scripts/check_version.py."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import check_version  # noqa: E402


def _write_ini(root: Path, v1: str, v2: str | None = None, v3: str | None = None) -> None:
    v2 = v1 if v2 is None else v2
    v3 = v1 if v3 is None else v3
    content = (
        "[common_esp01s]\n"
        f'build_flags = -DLUMIWATT_VERSION=\\"{v1}\\"\n'
        "[env:esp01s_updater]\n"
        f'build_flags = -DLUMIWATT_VERSION=\\"{v2}\\"\n'
        "[env:native]\n"
        f'build_flags = -DLUMIWATT_VERSION=\\"{v3}\\"\n'
    )
    (root / "platformio.ini").write_text(content, encoding="utf-8")


def _write_release(root: Path, version: str) -> None:
    rel_dir = root / ".release"
    ver_dir = rel_dir / f"v{version}"
    ver_dir.mkdir(parents=True, exist_ok=True)
    (ver_dir / "lumiwatt-de.bin").write_bytes(b"\xe9\x00\x00\x00")
    (rel_dir / "latest.json").write_text(
        json.dumps({"version": version}) + "\n", encoding="utf-8"
    )


def _git(root: Path, *args: str) -> None:
    subprocess.run(
        ["git", *args],
        cwd=str(root),
        check=True,
        capture_output=True,
        text=True,
    )


def _init_repo(root: Path) -> None:
    _git(root, "init")
    _git(root, "config", "user.name", "Test User")
    _git(root, "config", "user.email", "test@example.com")
    (root / "src").mkdir(exist_ok=True)
    (root / "src" / "main.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
    (root / "README.md").write_text("# Test\n", encoding="utf-8")
    _write_ini(root, "0.1.0")
    _write_release(root, "0.1.0")
    _git(root, "add", ".")
    _git(root, "commit", "-m", "Initial release v0.1.0")


def test_parse_semver() -> None:
    assert check_version.parse_semver("0.1.2") == (0, 1, 2)
    assert check_version.parse_semver("1.10.0") > check_version.parse_semver("1.2.9")
    for bad in ("v0.1.2", "0.1", "1.2.3-beta", "abc"):
        try:
            check_version.parse_semver(bad)
        except ValueError:
            continue
        raise AssertionError(f"Expected ValueError for '{bad}'")


def test_read_platformio_version() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        _write_ini(root, "0.2.0")
        assert check_version.read_platformio_version(root / "platformio.ini") == "0.2.0"

        _write_ini(root, "0.2.0", "0.2.1", "0.2.0")
        try:
            check_version.read_platformio_version(root / "platformio.ini")
        except ValueError as exc:
            assert "Inconsistent" in str(exc)
        else:
            raise AssertionError("Expected ValueError for mismatched versions")

        _write_ini(root, "0.2")
        try:
            check_version.read_platformio_version(root / "platformio.ini")
        except ValueError as exc:
            assert "Invalid SemVer" in str(exc)
        else:
            raise AssertionError("Expected ValueError for invalid SemVer")


def test_evaluate_flows() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        _init_repo(root)
        gh_out = root / "gh_output.txt"

        # 1) Already released, no changes -> CI passes, release --allow-skip skips, strict release fails
        assert check_version.evaluate(mode="ci", root=root, github_output=str(gh_out)) == 0
        assert "should_release=false" in gh_out.read_text(encoding="utf-8")

        gh_out.unlink()
        assert (
            check_version.evaluate(
                mode="release", allow_skip=True, root=root, github_output=str(gh_out)
            )
            == 0
        )
        assert "should_release=false" in gh_out.read_text(encoding="utf-8")

        assert check_version.evaluate(mode="release", root=root) == 1

        # 2) Docs-only change after release -> still OK to skip
        (root / "README.md").write_text("# Updated docs\n", encoding="utf-8")
        _git(root, "add", "README.md")
        _git(root, "commit", "-m", "Docs update")
        assert check_version.evaluate(mode="ci", root=root) == 0
        assert check_version.evaluate(mode="release", allow_skip=True, root=root) == 0

        # 3) Firmware change without bumping version -> CI & release fail
        (root / "src" / "main.cpp").write_text("int main() { return 1; }\n", encoding="utf-8")
        _git(root, "add", "src/main.cpp")
        _git(root, "commit", "-m", "Firmware change without bump")
        assert check_version.evaluate(mode="ci", root=root) == 1
        assert check_version.evaluate(mode="release", allow_skip=True, root=root) == 1

        # 4) Bump version to 0.1.1 -> CI & release pass with should_release=true
        _write_ini(root, "0.1.1")
        _git(root, "add", "platformio.ini")
        _git(root, "commit", "-m", "Bump to 0.1.1")

        gh_out.unlink(missing_ok=True)
        assert (
            check_version.evaluate(
                mode="release", allow_skip=True, root=root, github_output=str(gh_out)
            )
            == 0
        )
        out_text = gh_out.read_text(encoding="utf-8")
        assert "should_release=true" in out_text
        assert "tag=v0.1.1" in out_text
        assert "version=0.1.1" in out_text

        # 5) Mismatched tag fails
        assert check_version.evaluate(mode="release", tag_arg="v0.1.9", root=root) == 1

        # 6) Lower version than latest.json fails
        _write_ini(root, "0.0.9")
        assert check_version.evaluate(mode="ci", root=root) == 1


def main() -> int:
    test_parse_semver()
    test_read_platformio_version()
    test_evaluate_flows()
    print("OK: check_version.py unit tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
