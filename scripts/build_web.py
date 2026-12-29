#!/usr/bin/env python3
"""Bundles LumiWatt's zero-graphics SPA for a single language into a gzipped PROGMEM header."""

import gzip
import hashlib
import json
import os
import re
import sys
from pathlib import Path

SUPPORTED_LANGS = ("de", "en", "fr", "es", "it")


def detect_project_root() -> Path:
    try:
        Import("env")  # type: ignore[name-defined]
        return Path(env["PROJECT_DIR"])  # type: ignore[name-defined]
    except Exception:
        return Path(__file__).resolve().parent.parent


def detect_lang(default: str = "en") -> str:
    env_lang = os.environ.get("LUMIWATT_LANG")
    if env_lang in SUPPORTED_LANGS:
        return env_lang
    try:
        Import("env")  # type: ignore[name-defined]
        for flag in env.get("BUILD_FLAGS", []):  # type: ignore[name-defined]
            m = re.search(r'LUMIWATT_LANG=\\?"?([a-z]{2})\\?"?', str(flag))
            if m and m.group(1) in SUPPORTED_LANGS:
                return m.group(1)
    except Exception:
        pass
    return default


def validate_i18n(i18n_dir: Path) -> dict[str, dict[str, str]]:
    bundles: dict[str, dict[str, str]] = {}
    for lang in SUPPORTED_LANGS:
        p = i18n_dir / f"{lang}.json"
        if not p.exists():
            raise FileNotFoundError(f"Missing i18n file: {p}")
        data = json.loads(p.read_text(encoding="utf-8"))
        if not isinstance(data, dict):
            raise ValueError(f"{p} must contain a flat JSON object")
        for k, v in data.items():
            if not isinstance(v, str) or not v.strip():
                raise ValueError(f"Empty/invalid translation for '{k}' in {p.name}")
        bundles[lang] = data

    base_keys = set(bundles["en"].keys())
    for lang in SUPPORTED_LANGS:
        keys = set(bundles[lang].keys())
        missing = sorted(base_keys - keys)
        extra = sorted(keys - base_keys)
        if missing or extra:
            raise ValueError(f"i18n mismatch in {lang}.json: missing={missing}, extra={extra}")
    return bundles


def minify_css(css: str) -> str:
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
    css = re.sub(r"\s+", " ", css)
    css = re.sub(r"\s*([{};:,>])\s*", r"\1", css)
    return css.strip()


def build_web_assets(project_root: Path, lang: str) -> Path:
    web_dir = project_root / "src" / "web"
    out_dir = web_dir / "generated"
    out_dir.mkdir(parents=True, exist_ok=True)

    bundles = validate_i18n(web_dir / "i18n")
    merged = dict(bundles["en"])
    merged.update(bundles[lang])

    html = (web_dir / "index.html").read_text(encoding="utf-8")
    css = minify_css((web_dir / "app.css").read_text(encoding="utf-8"))
    js = (web_dir / "app.js").read_text(encoding="utf-8")

    html = html.replace("/*__LUMIWATT_CSS__*/", css)
    html = html.replace("/*__LUMIWATT_LANG__*/", lang)
    html = html.replace("/*__LUMIWATT_I18N__*/", json.dumps(merged, ensure_ascii=False, separators=(",", ":")))
    html = html.replace("/*__LUMIWATT_JS__*/", js)

    gz = gzip.compress(html.encode("utf-8"), compresslevel=9, mtime=0)
    etag = hashlib.sha256(gz).hexdigest()[:16]

    out_file = out_dir / "web_assets.h"
    lines = [
        "#ifndef LUMIWATT_WEB_ASSETS_H",
        "#define LUMIWATT_WEB_ASSETS_H",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "#ifdef ARDUINO",
        "#include <pgmspace.h>",
        "#else",
        "#define PROGMEM",
        "#endif",
        "",
        f'#define WEB_ASSET_LANG "{lang}"',
        f'#define WEB_ASSET_ETAG "\\"{etag}\\""',
        f"static const size_t WEB_INDEX_GZ_LEN = {len(gz)};",
        "static const uint8_t WEB_INDEX_GZ[] PROGMEM = {",
    ]
    for i in range(0, len(gz), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in gz[i:i + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        "#endif // LUMIWATT_WEB_ASSETS_H",
        "",
    ])
    out_file.write_text("\n".join(lines), encoding="utf-8")
    print(f"[build_web] lang={lang} html={len(html)}B gz={len(gz)}B etag={etag}")
    return out_file


if __name__ == "__main__":
    root = detect_project_root()
    target_lang = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] in SUPPORTED_LANGS else detect_lang("en")
    build_web_assets(root, target_lang)
else:
    build_web_assets(detect_project_root(), detect_lang("en"))
