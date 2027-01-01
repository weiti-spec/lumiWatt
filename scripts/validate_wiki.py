#!/usr/bin/env python3
"""Validate an OKF v0.2 Knowledge Bundle and LLM Wiki conventions (stdlib-only)."""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BUNDLE = ROOT / "docs" / "wiki"

ACTOR_RE = re.compile(r"^([^/\s]+/[^/\s]+|human:[^\s]+|process:[^\s]+)$")
ISO_DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
ISO_DATETIME_RE = re.compile(
    r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?(?:Z|[+-]\d{2}:\d{2})$"
)
MD_LINK_RE = re.compile(r"(?<!!)\[[^\]]+\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
FOOTNOTE_DEF_RE = re.compile(r"^\[\^([^\]]+)\]:\s*(.+)$", re.MULTILINE)
FOOTNOTE_REF_RE = re.compile(r"\[\^([^\]]+)\](?!:)")
FENCED_BLOCK_RE = re.compile(r"```.*?```", re.DOTALL)
INLINE_CODE_RE = re.compile(r"`[^`\n]+`")
ALLOWED_STATUS = {"draft", "stable", "deprecated"}


# ---------------------------------------------------------------------------
# Minimal YAML frontmatter parser (stdlib-only)
# Supports: scalars (quoted/unquoted), bool/int, inline lists/maps,
# nested block maps, and block lists of maps/scalars.
# ---------------------------------------------------------------------------

def _split_top_level(text: str, sep: str = ",") -> list[str]:
    items: list[str] = []
    buf: list[str] = []
    in_single = False
    in_double = False
    depth_sq = 0
    depth_cu = 0
    i = 0
    while i < len(text):
        ch = text[i]
        if ch == "'" and not in_double:
            in_single = not in_single
        elif ch == '"' and not in_single and (i == 0 or text[i - 1] != "\\"):
            in_double = not in_double
        elif not in_single and not in_double:
            if ch == "[":
                depth_sq += 1
            elif ch == "]":
                depth_sq -= 1
            elif ch == "{":
                depth_cu += 1
            elif ch == "}":
                depth_cu -= 1
            elif ch == sep and depth_sq == 0 and depth_cu == 0:
                part = "".join(buf).strip()
                if part:
                    items.append(part)
                buf = []
                i += 1
                continue
        buf.append(ch)
        i += 1
    part = "".join(buf).strip()
    if part:
        items.append(part)
    return items


def _strip_comment(line: str) -> str:
    in_single = False
    in_double = False
    for i, ch in enumerate(line):
        if ch == "'" and not in_double:
            in_single = not in_single
        elif ch == '"' and not in_single and (i == 0 or line[i - 1] != "\\"):
            in_double = not in_double
        elif ch == "#" and not in_single and not in_double:
            if i == 0 or line[i - 1].isspace():
                return line[:i].rstrip()
    return line


def _parse_scalar(val: str) -> Any:
    s = val.strip()
    if s == "":
        return ""
    if (s.startswith('"') and s.endswith('"')) or (s.startswith("'") and s.endswith("'")):
        inner = s[1:-1]
        if s.startswith('"'):
            inner = inner.replace('\\"', '"').replace("\\\\", "\\")
        return inner
    if s.startswith("[") and s.endswith("]"):
        inner = s[1:-1].strip()
        if not inner:
            return []
        return [_parse_scalar(p) for p in _split_top_level(inner)]
    if s.startswith("{") and s.endswith("}"):
        inner = s[1:-1].strip()
        if not inner:
            return {}
        out: dict[str, Any] = {}
        for part in _split_top_level(inner):
            if ":" not in part:
                raise ValueError(f"Invalid inline mapping entry: {part!r}")
            k, v = part.split(":", 1)
            out[k.strip()] = _parse_scalar(v)
        return out
    low = s.lower()
    if low == "true":
        return True
    if low == "false":
        return False
    if low in ("null", "~"):
        return None
    if re.fullmatch(r"-?\d+", s):
        return int(s)
    return s


def parse_yaml_block(text: str) -> dict[str, Any]:
    raw_lines = [_strip_comment(ln) for ln in text.splitlines()]
    lines = [(len(ln) - len(ln.lstrip(" ")), ln.strip()) for ln in raw_lines if ln.strip()]

    def parse_node(idx: int, min_indent: int) -> tuple[Any, int]:
        if idx >= len(lines):
            return None, idx
        indent, content = lines[idx]
        if indent < min_indent:
            return None, idx
        if content.startswith("- ") or content == "-":
            return parse_list(idx, indent)
        return parse_map(idx, indent)

    def parse_list(idx: int, list_indent: int) -> tuple[list[Any], int]:
        items: list[Any] = []
        while idx < len(lines):
            indent, content = lines[idx]
            if indent < list_indent:
                break
            if indent != list_indent or not (content.startswith("- ") or content == "-"):
                break
            after = content[1:].strip() if content == "-" else content[2:].strip()
            idx += 1
            if not after:
                val, idx = parse_node(idx, list_indent + 1)
                items.append(val)
            elif re.match(r"^[A-Za-z0-9_.-]+:\s", after) or after.endswith(":"):
                # Mapping starting on same line as '-'
                if after.startswith("{") and after.endswith("}"):
                    items.append(_parse_scalar(after))
                else:
                    item: dict[str, Any] = {}
                    k, v = after.split(":", 1)
                    k = k.strip()
                    v = v.strip()
                    if v == "":
                        sub, idx = parse_node(idx, list_indent + 2)
                        item[k] = sub
                    else:
                        item[k] = _parse_scalar(v)
                    while idx < len(lines) and lines[idx][0] > list_indent:
                        sub_indent, sub_content = lines[idx]
                        if ":" not in sub_content:
                            raise ValueError(f"Invalid mapping line in list item: {sub_content!r}")
                        sk, sv = sub_content.split(":", 1)
                        sk = sk.strip()
                        sv = sv.strip()
                        idx += 1
                        if sv == "":
                            sval, idx = parse_node(idx, sub_indent + 1)
                            item[sk] = sval
                        else:
                            item[sk] = _parse_scalar(sv)
                    items.append(item)
            else:
                items.append(_parse_scalar(after))
        return items, idx

    def parse_map(idx: int, map_indent: int) -> tuple[dict[str, Any], int]:
        mapping: dict[str, Any] = {}
        while idx < len(lines):
            indent, content = lines[idx]
            if indent < map_indent:
                break
            if indent != map_indent:
                raise ValueError(f"Unexpected indentation at line: {content!r}")
            if content.startswith("- "):
                break
            if ":" not in content:
                raise ValueError(f"Expected 'key: value' line, got: {content!r}")
            k, v = content.split(":", 1)
            k = k.strip()
            v = v.strip()
            idx += 1
            if v == "":
                sub, idx = parse_node(idx, map_indent + 1)
                mapping[k] = sub
            else:
                mapping[k] = _parse_scalar(v)
        return mapping, idx

    if not lines:
        return {}
    result, _ = parse_map(0, lines[0][0])
    return result


def split_frontmatter(text: str) -> tuple[dict[str, Any] | None, str, str | None]:
    """Return (frontmatter_dict_or_None, body, parse_error_or_None)."""
    if text.startswith("\ufeff"):
        text = text[1:]
    if not text.startswith("---\n") and not text.startswith("---\r\n"):
        return None, text, None
    lines = text.splitlines()
    end_idx = None
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            end_idx = i
            break
    if end_idx is None:
        return None, text, "Unclosed YAML frontmatter block"
    fm_text = "\n".join(lines[1:end_idx])
    body = "\n".join(lines[end_idx + 1 :])
    try:
        data = parse_yaml_block(fm_text)
    except ValueError as exc:
        return None, body, f"YAML parse error: {exc}"
    return data, body, None


# ---------------------------------------------------------------------------
# Validation logic
# ---------------------------------------------------------------------------

def _is_external_url(target: str) -> bool:
    return target.startswith(("http://", "https://", "mailto:", "tel:"))


def _parse_iso_datetime(value: Any) -> datetime | None:
    if not isinstance(value, str) or not ISO_DATETIME_RE.fullmatch(value):
        return None
    normalized = value[:-1] + "+00:00" if value.endswith("Z") else value
    try:
        return datetime.fromisoformat(normalized)
    except ValueError:
        return None


def _resolve_target(target: str, file_path: Path, bundle: Path) -> Path:
    clean = target.split("#", 1)[0]
    if clean.startswith("/"):
        return (bundle / clean.lstrip("/")).resolve()
    return (file_path.parent / clean).resolve()


def _strip_code(text: str) -> str:
    return INLINE_CODE_RE.sub("", FENCED_BLOCK_RE.sub("", text))


def validate_bundle(bundle: Path) -> tuple[list[str], list[str]]:
    """Return (errors, warnings)."""
    errors: list[str] = []
    warnings: list[str] = []
    bundle = bundle.resolve()

    if not bundle.is_dir():
        return [f"Bundle directory does not exist: {bundle}"], []

    root_index = bundle / "index.md"
    if not root_index.is_file():
        errors.append("Missing root index.md")

    concept_files: list[Path] = []
    inbound_links: dict[Path, set[Path]] = {}
    now_utc = datetime.now(timezone.utc)

    for md_path in sorted(bundle.rglob("*.md")):
        rel = md_path.relative_to(bundle).as_posix()
        text = md_path.read_text(encoding="utf-8")
        fm, body, parse_err = split_frontmatter(text)
        if parse_err:
            errors.append(f"{rel}: {parse_err}")
            continue

        name = md_path.name
        if name == "index.md":
            if md_path.parent == bundle:
                if fm is not None:
                    extra_keys = set(fm.keys()) - {"okf_version"}
                    if extra_keys:
                        errors.append(
                            f"{rel}: root index.md frontmatter may only contain 'okf_version', found: {sorted(extra_keys)}"
                        )
                    if fm.get("okf_version") != "0.2":
                        errors.append(
                            f"{rel}: okf_version must be \"0.2\", got {fm.get('okf_version')!r}"
                        )
            else:
                if fm is not None:
                    errors.append(f"{rel}: subdirectory index.md must not contain frontmatter")
            # Validate links in index.md
            for target in MD_LINK_RE.findall(_strip_code(body)):
                if target.startswith("#") or _is_external_url(target):
                    continue
                resolved = _resolve_target(target, md_path, bundle)
                if not resolved.exists():
                    errors.append(f"{rel}: broken link target '{target}'")
            continue

        if name == "log.md":
            if fm is not None:
                errors.append(f"{rel}: log.md must not contain frontmatter")
            headings = re.findall(r"^##\s+(.+)$", body, re.MULTILINE)
            if not headings:
                errors.append(f"{rel}: log.md must contain at least one '## YYYY-MM-DD' heading")
            dates: list[str] = []
            for h in headings:
                h_clean = h.strip()
                if not ISO_DATE_RE.fullmatch(h_clean):
                    errors.append(f"{rel}: invalid log date heading '## {h_clean}' (expected YYYY-MM-DD)")
                else:
                    try:
                        datetime.strptime(h_clean, "%Y-%m-%d")
                    except ValueError:
                        errors.append(f"{rel}: invalid calendar date '## {h_clean}'")
                    dates.append(h_clean)
            if dates != sorted(dates, reverse=True):
                errors.append(f"{rel}: log.md date headings must be ordered newest-first")
            for target in MD_LINK_RE.findall(_strip_code(body)):
                if target.startswith("#") or _is_external_url(target):
                    continue
                resolved = _resolve_target(target, md_path, bundle)
                if not resolved.exists():
                    errors.append(f"{rel}: broken link target '{target}'")
            continue

        # Concept document
        concept_files.append(md_path.resolve())
        inbound_links.setdefault(md_path.resolve(), set())

        if fm is None:
            errors.append(f"{rel}: missing required YAML frontmatter")
            continue

        ctype = fm.get("type")
        if not isinstance(ctype, str) or not ctype.strip():
            errors.append(f"{rel}: missing or empty required 'type' field")

        if "status" in fm and fm["status"] not in ALLOWED_STATUS:
            errors.append(f"{rel}: invalid status {fm['status']!r} (expected one of {sorted(ALLOWED_STATUS)})")

        if "generated" in fm:
            gen = fm["generated"]
            if not isinstance(gen, dict):
                errors.append(f"{rel}: 'generated' must be a mapping")
            else:
                gby = gen.get("by")
                if not isinstance(gby, str) or not ACTOR_RE.fullmatch(gby):
                    errors.append(f"{rel}: invalid generated.by actor {gby!r}")
                if "at" in gen and _parse_iso_datetime(gen.get("at")) is None:
                    errors.append(f"{rel}: invalid generated.at ISO-8601 UTC datetime {gen.get('at')!r}")

        if "verified" in fm:
            ver = fm["verified"]
            ver_list = [ver] if isinstance(ver, dict) else ver
            if not isinstance(ver_list, list):
                errors.append(f"{rel}: 'verified' must be a mapping or list of mappings")
            else:
                for entry in ver_list:
                    if not isinstance(entry, dict):
                        errors.append(f"{rel}: each 'verified' entry must be a mapping")
                        continue
                    vby = entry.get("by")
                    if not isinstance(vby, str) or not ACTOR_RE.fullmatch(vby):
                        errors.append(f"{rel}: invalid verified.by actor {vby!r}")
                    if "at" in entry and _parse_iso_datetime(entry.get("at")) is None:
                        errors.append(f"{rel}: invalid verified.at ISO-8601 UTC datetime {entry.get('at')!r}")

        if "stale_after" in fm:
            sa = _parse_iso_datetime(fm["stale_after"])
            if sa is None:
                errors.append(f"{rel}: invalid stale_after ISO-8601 datetime {fm['stale_after']!r}")
            elif now_utc >= sa:
                warnings.append(f"{rel}: concept is stale (stale_after={fm['stale_after']})")

        # Path-valued top-level resource
        if isinstance(fm.get("resource"), str) and not _is_external_url(fm["resource"]):
            res_path = _resolve_target(fm["resource"], md_path, bundle)
            if not res_path.exists():
                errors.append(f"{rel}: resource path does not exist: '{fm['resource']}'")

        # Sources & footnotes
        source_ids: set[str] = set()
        if "sources" in fm:
            sources = fm["sources"]
            if not isinstance(sources, list):
                errors.append(f"{rel}: 'sources' must be a list")
            else:
                for s_entry in sources:
                    if not isinstance(s_entry, dict):
                        errors.append(f"{rel}: each 'sources' entry must be a mapping")
                        continue
                    s_res = s_entry.get("resource")
                    if not isinstance(s_res, str) or not s_res.strip():
                        errors.append(f"{rel}: 'sources' entry missing required 'resource'")
                    elif not _is_external_url(s_res) and not (" " in s_res):
                        resolved = _resolve_target(s_res, md_path, bundle)
                        if not resolved.exists():
                            errors.append(f"{rel}: source resource does not exist: '{s_res}'")
                    if isinstance(s_entry.get("id"), str) and s_entry["id"].strip():
                        source_ids.add(s_entry["id"].strip())
                    if "last_modified" in s_entry and _parse_iso_datetime(s_entry["last_modified"]) is None:
                        errors.append(f"{rel}: invalid sources.last_modified datetime {s_entry['last_modified']!r}")

        body_no_code = _strip_code(body)
        fn_defs = {m.group(1).strip() for m in FOOTNOTE_DEF_RE.finditer(body)}
        fn_refs = {m.group(1).strip() for m in FOOTNOTE_REF_RE.finditer(body_no_code)}
        for ref_id in sorted(fn_refs):
            if ref_id not in source_ids:
                errors.append(f"{rel}: footnote '[^{ref_id}]' has no matching sources[].id")
            if ref_id not in fn_defs:
                errors.append(f"{rel}: footnote '[^{ref_id}]' has no definition '[^{ref_id}]: ...'")

        # Attested Computation specific validation
        if ctype == "Attested Computation":
            runtime = fm.get("runtime")
            if not isinstance(runtime, str) or not runtime.strip():
                errors.append(f"{rel}: Attested Computation missing required 'runtime'")
            comp_path = fm.get("computation")
            if comp_path is not None:
                if not isinstance(comp_path, str) or not comp_path.strip():
                    errors.append(f"{rel}: 'computation' must be a non-empty path")
                elif not _is_external_url(comp_path):
                    if not _resolve_target(comp_path, md_path, bundle).exists():
                        errors.append(f"{rel}: computation path does not exist: '{comp_path}'")
            else:
                has_comp_heading = bool(re.search(r"^#\s+Computation\s*$", body, re.MULTILINE))
                has_fence = bool(FENCED_BLOCK_RE.search(body))
                if not (has_comp_heading and has_fence):
                    errors.append(
                        f"{rel}: Attested Computation requires 'computation' path or '# Computation' fenced block"
                    )
            for key in ("executor", "attester"):
                obj = fm.get(key)
                if isinstance(obj, dict) and isinstance(obj.get("resource"), str):
                    res = obj["resource"]
                    if not _is_external_url(res) and not _resolve_target(res, md_path, bundle).exists():
                        errors.append(f"{rel}: {key}.resource does not exist: '{res}'")

        # Body markdown links & inbound graph
        for target in MD_LINK_RE.findall(body_no_code):
            if target.startswith("#") or _is_external_url(target):
                continue
            resolved = _resolve_target(target, md_path, bundle)
            if not resolved.exists():
                errors.append(f"{rel}: broken link target '{target}'")
            elif resolved in inbound_links and resolved != md_path.resolve():
                inbound_links[resolved].add(md_path.resolve())
            elif resolved.suffix == ".md" and resolved != md_path.resolve():
                inbound_links.setdefault(resolved, set()).add(md_path.resolve())

    # Directory index coverage checks
    for directory in sorted([bundle, *[p for p in bundle.rglob("*") if p.is_dir()]]):
        idx_file = directory / "index.md"
        if not idx_file.is_file():
            warnings.append(f"{directory.relative_to(bundle).as_posix()}/: missing index.md")
            continue
        idx_text = idx_file.read_text(encoding="utf-8")
        _, idx_body, _ = split_frontmatter(idx_text)
        linked_paths: set[Path] = set()
        for target in MD_LINK_RE.findall(_strip_code(idx_body)):
            if target.startswith("#") or _is_external_url(target):
                continue
            linked_paths.add(_resolve_target(target, idx_file, bundle))
        for child in sorted(directory.iterdir()):
            if child.name.startswith("."):
                continue
            if child.is_dir():
                if child.resolve() not in linked_paths:
                    errors.append(
                        f"{idx_file.relative_to(bundle).as_posix()}: subdirectory '{child.name}/' is not linked"
                    )
            elif child.suffix == ".md" and child.name not in ("index.md", "log.md"):
                if child.resolve() not in linked_paths:
                    errors.append(
                        f"{idx_file.relative_to(bundle).as_posix()}: concept '{child.name}' is not linked"
                    )

    # Orphan warnings (no inbound links from other concept documents)
    for concept in concept_files:
        rel = concept.relative_to(bundle).as_posix()
        if rel == "overview.md":
            continue
        if not inbound_links.get(concept):
            warnings.append(f"{rel}: orphan concept (no inbound links from other concepts)")

    return errors, warnings


# ---------------------------------------------------------------------------
# Self-tests
# ---------------------------------------------------------------------------

def _write(path: Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")


def run_self_test() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)

        # 1. Valid minimal bundle with bare verified mapping
        b1 = base / "valid"
        _write(b1 / "index.md", '---\nokf_version: "0.2"\n---\n\n* [Overview](overview.md) - Root\n* [A](a.md) - Concept A\n')
        _write(b1 / "log.md", "# Log\n\n## 2027-01-02\n* **Update**: Updated [A](/a.md).\n\n## 2027-01-01\n* **Init**: Created.\n")
        _write(b1 / "overview.md", "---\ntype: Overview\ntitle: Overview\n---\n\nLinks to [A](/a.md).\n")
        _write(
            b1 / "a.md",
            "---\n"
            "type: Reference\n"
            "title: Concept A\n"
            "status: stable\n"
            "generated: { by: antigravity/gemini, at: 2027-01-01T00:00:00Z }\n"
            "verified: { by: human:dev, at: 2027-01-02T00:00:00Z }\n"
            "sources:\n"
            "  - id: s1\n"
            "    resource: https://example.com/spec\n"
            "    title: Spec\n"
            "---\n\nClaim.[^s1]\n\n[^s1]: Spec\n",
        )
        errs, warns = validate_bundle(b1)
        assert not errs, f"Expected valid bundle to pass, got errors: {errs}"
        assert not warns, f"Expected no warnings, got: {warns}"

        # 2. Missing type
        b2 = base / "missing_type"
        _write(b2 / "index.md", '---\nokf_version: "0.2"\n---\n\n* [A](a.md) - A\n')
        _write(b2 / "a.md", "---\ntitle: No Type\n---\n\nBody\n")
        errs, _ = validate_bundle(b2)
        assert any("missing or empty required 'type'" in e for e in errs), f"Missing type check failed: {errs}"

        # 3. Subdir index.md with frontmatter
        b3 = base / "bad_subdir_index"
        _write(b3 / "index.md", '---\nokf_version: "0.2"\n---\n\n* [Sub](sub/) - Sub\n')
        _write(b3 / "sub" / "index.md", "---\ntype: Bad\n---\n\n* [A](a.md) - A\n")
        _write(b3 / "sub" / "a.md", "---\ntype: Note\n---\n\nHi\n")
        errs, _ = validate_bundle(b3)
        assert any("must not contain frontmatter" in e for e in errs), f"Subdir index check failed: {errs}"

        # 4. Misordered log.md dates
        b4 = base / "bad_log"
        _write(b4 / "index.md", '---\nokf_version: "0.2"\n---\n')
        _write(b4 / "log.md", "# Log\n\n## 2026-01-01\n* Old\n\n## 2027-01-01\n* New\n")
        errs, _ = validate_bundle(b4)
        assert any("newest-first" in e for e in errs), f"Log order check failed: {errs}"

        # 5. Broken footnote and broken link
        b5 = base / "bad_refs"
        _write(b5 / "index.md", '---\nokf_version: "0.2"\n---\n\n* [A](a.md) - A\n')
        _write(b5 / "a.md", "---\ntype: Note\n---\n\nClaim.[^missing] See [X](/nope.md).\n")
        errs, _ = validate_bundle(b5)
        assert any("missing" in e and "sources[].id" in e for e in errs), f"Footnote check failed: {errs}"
        assert any("broken link target '/nope.md'" in e for e in errs), f"Link check failed: {errs}"

    print("OK: validate_wiki.py self-tests passed")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate LumiWatt OKF v0.2 wiki bundle")
    parser.add_argument("--bundle", default=str(DEFAULT_BUNDLE), help="Path to OKF v0.2 bundle (default: docs/wiki)")
    parser.add_argument("--self-test", action="store_true", help="Run built-in validator unit tests")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    bundle_path = Path(args.bundle)
    errors, warnings = validate_bundle(bundle_path)
    for w in warnings:
        print(f"WARN: {w}")
    for e in errors:
        print(f"ERROR: {e}", file=sys.stderr)
    if errors:
        print(f"FAIL: {len(errors)} error(s), {len(warnings)} warning(s)", file=sys.stderr)
        return 1
    print(f"OK: OKF v0.2 bundle '{bundle_path}' valid (0 errors, {len(warnings)} warnings)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
