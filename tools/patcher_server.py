#!/usr/bin/env python3
"""Local HTTP helper server for LumiWatt Firmware Patcher & Deployer.

Binds strictly to 127.0.0.1 and serves tools/wifi-patcher.html over
http://localhost so browsers enable Web Serial (USB-ESP01S flashing) and
provides a CSRF-protected local proxy for Tasmota HTTP Web-OTA (/u2).

Zero third-party dependencies (Python 3 standard library only).
"""

from __future__ import annotations

import argparse
import base64
import html
import http.client
import ipaddress
import json
import re
import secrets
import sys
import urllib.parse
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

MAX_JSON_BYTES = 4096
MAX_FIRMWARE_BYTES = 2 * 1024 * 1024  # 2 MB
MAX_TASMOTA_RESP_BYTES = 65536
TOOLS_DIR = Path(__file__).resolve().parent
HTML_PATH = TOOLS_DIR / "wifi-patcher.html"
SAFE_FILENAME_RE = re.compile(r"^[A-Za-z0-9._-]+$")
HOSTNAME_RE = re.compile(r"^[A-Za-z0-9](?:[A-Za-z0-9.-]*[A-Za-z0-9])?$")


def validate_tasmota_host(raw: str) -> tuple[str, int]:
    """Validate and parse a Tasmota target host/IP (optionally with http:// and :port)."""
    if not isinstance(raw, str):
        raise ValueError("invalid_host")
    text = raw.strip()
    if not text or any(ord(ch) <= 0x20 or ord(ch) == 0x7F for ch in text):
        raise ValueError("invalid_host")
    if "://" not in text:
        text = f"http://{text}"
    parsed = urllib.parse.urlsplit(text)
    if parsed.scheme != "http":
        raise ValueError("invalid_host")
    if parsed.username is not None or parsed.password is not None:
        raise ValueError("invalid_host")
    if parsed.path not in ("", "/") or parsed.query or parsed.fragment:
        raise ValueError("invalid_host")
    hostname = parsed.hostname
    if not hostname:
        raise ValueError("invalid_host")
    try:
        port = parsed.port if parsed.port is not None else 80
    except ValueError as exc:
        raise ValueError("invalid_host") from exc
    if not (1 <= port <= 65535):
        raise ValueError("invalid_host")

    # Accept IPv4/IPv6 literals or conservative DNS/mDNS hostnames
    try:
        ipaddress.ip_address(hostname)
    except ValueError:
        if len(hostname) > 253 or not HOSTNAME_RE.match(hostname) or ".." in hostname:
            raise ValueError("invalid_host")
    return hostname, port


def format_host_header(hostname: str, port: int) -> str:
    host_part = f"[{hostname}]" if ":" in hostname else hostname
    return f"{host_part}:{port}" if port != 80 else host_part


def sanitize_filename(raw: str | None) -> str:
    if not raw:
        return "firmware.bin"
    name = raw.strip()
    if not SAFE_FILENAME_RE.match(name) or name in (".", ".."):
        return "firmware.bin"
    return name[:120]


def strip_html_snippet(raw_bytes: bytes) -> str:
    text = raw_bytes.decode("utf-8", errors="replace")
    text = re.sub(r"(?is)<(script|style)\b[^>]*>.*?</\1>", " ", text)
    text = re.sub(r"(?s)<[^>]+>", " ", text)
    text = html.unescape(text)
    text = re.sub(r"\s+", " ", text).strip()
    return text[:240]


def classify_tasmota_upload_response(status: int, text: str) -> tuple[bool, str]:
    """Classify Tasmota /u2 HTTP upload responses into (ok, error_code)."""
    if status in (401, 403):
        return False, "auth_required"

    low = text.lower()
    space_markers = (
        "not enough space",
        "nicht genügend speicher",
        "nicht genug speicher",
        "upload buffer miscompare",
        "not enough flash",
    )
    if any(marker in low for marker in space_markers) or ("space" in low and "failed" in low):
        return False, "not_enough_space"

    fail_markers = (
        "upload failed",
        "fehlgeschlagen",
        "abort",
        "invalid",
        "ungültig",
        "wrong",
        "falsch",
        "error",
        "fehler",
    )
    if status >= 400 or any(marker in low for marker in fail_markers):
        return False, "upload_failed"

    if 200 <= status < 300:
        return True, "ok"

    return False, "upload_failed"


def build_multipart_upload(filename: str, payload: bytes) -> tuple[bytes, str]:
    boundary = f"----LumiWattPatcher{secrets.token_hex(12)}"
    header = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="u2"; filename="{filename}"\r\n'
        f"Content-Type: application/octet-stream\r\n\r\n"
    ).encode("ascii")
    footer = f"\r\n--{boundary}--\r\n".encode("ascii")
    return header + payload + footer, f"multipart/form-data; boundary={boundary}"


def make_handler(token: str, html_path: Path = HTML_PATH) -> type[BaseHTTPRequestHandler]:
    class PatcherHandler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, format: str, *args: object) -> None:  # noqa: A002
            # Do not log request headers, credentials, or query payloads.
            return

        def _server_port(self) -> int:
            return int(self.server.server_address[1])

        def _allowed_hosts(self) -> set[str]:
            port = self._server_port()
            return {f"127.0.0.1:{port}", f"localhost:{port}"}

        def _is_allowed_local_request(self, require_token: bool = False) -> bool:
            host = (self.headers.get("Host") or "").strip().lower()
            allowed_hosts = self._allowed_hosts()
            if host not in allowed_hosts:
                return False

            origin = self.headers.get("Origin")
            if origin is not None:
                origin_norm = origin.strip().lower()
                if origin_norm not in {f"http://{h}" for h in allowed_hosts}:
                    return False

            if require_token:
                supplied = self.headers.get("X-Patcher-Token") or ""
                if not secrets.compare_digest(supplied, token):
                    return False
            return True

        def _send_json(self, status: int, data: dict) -> None:
            body = json.dumps(data).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            if status >= 400:
                self.close_connection = True
                self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)

        def _read_exact(self, length: int) -> bytes:
            remaining = length
            chunks: list[bytes] = []
            while remaining > 0:
                chunk = self.rfile.read(remaining)
                if not chunk:
                    raise ValueError("truncated_body")
                chunks.append(chunk)
                remaining -= len(chunk)
            return b"".join(chunks)

        def _parse_content_length(self, max_bytes: int) -> int:
            raw = self.headers.get("Content-Length")
            if raw is None:
                raise ValueError("invalid_length")
            try:
                length = int(raw.strip())
            except ValueError as exc:
                raise ValueError("invalid_length") from exc
            if length < 1 or length > max_bytes:
                raise ValueError("invalid_length")
            return length

        def do_GET(self) -> None:  # noqa: N802
            path = urllib.parse.urlsplit(self.path).path
            if not self._is_allowed_local_request(require_token=False):
                self._send_json(403, {"ok": False, "code": "forbidden"})
                return

            if path in ("/", "/wifi-patcher.html"):
                if not html_path.is_file():
                    self._send_json(404, {"ok": False, "code": "not_found"})
                    return
                body = html_path.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "no-store")
                self.send_header("X-Content-Type-Options", "nosniff")
                self.end_headers()
                self.wfile.write(body)
                return

            if path == "/api/capabilities":
                self._send_json(200, {"server": True, "tasmotaProxy": True, "token": token})
                return

            self._send_json(404, {"ok": False, "code": "not_found"})

        def do_POST(self) -> None:  # noqa: N802
            path = urllib.parse.urlsplit(self.path).path
            if not self._is_allowed_local_request(require_token=True):
                self._send_json(403, {"ok": False, "code": "forbidden"})
                return

            if path == "/api/tasmota-check":
                self._handle_tasmota_check()
                return
            if path == "/api/tasmota-upload":
                self._handle_tasmota_upload()
                return

            self._send_json(404, {"ok": False, "code": "not_found"})

        def _handle_tasmota_check(self) -> None:
            try:
                length = self._parse_content_length(MAX_JSON_BYTES)
                body = json.loads(self._read_exact(length).decode("utf-8"))
                if not isinstance(body, dict):
                    raise ValueError("invalid_json")
                hostname, port = validate_tasmota_host(body.get("host", ""))
            except (ValueError, UnicodeDecodeError, json.JSONDecodeError) as exc:
                self._send_json(400, {"ok": False, "code": str(exc) or "bad_request"})
                return

            username = body.get("username")
            password = body.get("password")
            user_str = username if isinstance(username, str) and username else "admin"
            headers = {"Referer": f"http://{format_host_header(hostname, port)}/"}
            if isinstance(password, str) and password:
                creds = f"{user_str}:{password}".encode("utf-8")
                headers["Authorization"] = f"Basic {base64.b64encode(creds).decode('ascii')}"

            conn: http.client.HTTPConnection | None = None
            try:
                conn = http.client.HTTPConnection(hostname, port, timeout=5)
                conn.request("GET", "/cm?cmnd=Status%202", headers=headers)
                resp = conn.getresponse()
                raw = resp.read(MAX_TASMOTA_RESP_BYTES)
                status = resp.status
            except (OSError, http.client.HTTPException) as exc:
                self._send_json(502, {"ok": False, "code": "unreachable", "detail": str(exc)[:180]})
                return
            finally:
                if conn is not None:
                    conn.close()

            if status in (401, 403):
                self._send_json(200, {"ok": False, "code": "auth_required", "httpStatus": status})
                return
            if status != 200:
                self._send_json(200, {"ok": False, "code": "http_error", "httpStatus": status})
                return

            try:
                data = json.loads(raw.decode("utf-8", errors="replace"))
                fwr = data.get("StatusFWR") if isinstance(data, dict) else None
                if isinstance(fwr, dict):
                    self._send_json(200, {
                        "ok": True,
                        "code": "ok",
                        "httpStatus": 200,
                        "version": str(fwr.get("Version", "")),
                        "hardware": str(fwr.get("Hardware", "")),
                        "core": str(fwr.get("Core", "")),
                    })
                    return
            except json.JSONDecodeError:
                pass

            self._send_json(200, {
                "ok": True,
                "code": "ok",
                "httpStatus": 200,
                "detail": strip_html_snippet(raw),
            })

        def _handle_tasmota_upload(self) -> None:
            raw_host = self.headers.get("X-Tasmota-Host") or ""
            try:
                hostname, port = validate_tasmota_host(raw_host)
            except ValueError:
                self._send_json(400, {"ok": False, "code": "invalid_host"})
                return

            auth_header = self.headers.get("X-Tasmota-Auth")
            if auth_header is not None:
                if (
                    not auth_header.startswith("Basic ")
                    or "\r" in auth_header
                    or "\n" in auth_header
                ):
                    self._send_json(400, {"ok": False, "code": "invalid_auth"})
                    return

            try:
                length = self._parse_content_length(MAX_FIRMWARE_BYTES)
                fw_bytes = self._read_exact(length)
            except ValueError:
                self._send_json(400, {"ok": False, "code": "invalid_length"})
                return

            is_esp_bin = fw_bytes.startswith(b"\xe9")
            is_gzip = fw_bytes.startswith(b"\x1f\x8b")
            if not (is_esp_bin or is_gzip):
                self._send_json(400, {"ok": False, "code": "invalid_firmware"})
                return

            safe_name = sanitize_filename(self.headers.get("X-Firmware-Name"))
            mp_body, mp_content_type = build_multipart_upload(safe_name, fw_bytes)
            host_hdr = format_host_header(hostname, port)
            headers = {
                "Content-Type": mp_content_type,
                "Content-Length": str(len(mp_body)),
                "Referer": f"http://{host_hdr}/up",
                "Origin": f"http://{host_hdr}",
            }
            if auth_header:
                headers["Authorization"] = auth_header

            conn: http.client.HTTPConnection | None = None
            try:
                conn = http.client.HTTPConnection(hostname, port, timeout=90)
                conn.request("POST", "/u2", body=mp_body, headers=headers)
                resp = conn.getresponse()
                raw_resp = resp.read(MAX_TASMOTA_RESP_BYTES)
                status = resp.status
            except (OSError, http.client.HTTPException) as exc:
                self._send_json(502, {"ok": False, "code": "unreachable", "detail": str(exc)[:180]})
                return
            finally:
                if conn is not None:
                    conn.close()

            detail = strip_html_snippet(raw_resp)
            ok, code = classify_tasmota_upload_response(status, detail)
            self._send_json(200, {
                "ok": ok,
                "code": code,
                "httpStatus": status,
                "detail": detail,
            })

    return PatcherHandler


def create_server(port: int = 8765, html_path: Path = HTML_PATH) -> tuple[ThreadingHTTPServer, str]:
    """Create a ThreadingHTTPServer bound strictly to 127.0.0.1 and return (server, csrf_token)."""
    token = secrets.token_urlsafe(24)
    handler_cls = make_handler(token, html_path=html_path)
    server = ThreadingHTTPServer(("127.0.0.1", port), handler_cls)
    return server, token


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Start local LumiWatt Firmware Patcher & Deployer server (127.0.0.1 only)"
    )
    parser.add_argument("--port", type=int, default=8765, help="Local TCP port (default: 8765, 0 = auto)")
    parser.add_argument("--no-open", action="store_true", help="Do not open browser automatically")
    args = parser.parse_args()

    try:
        server, _token = create_server(port=args.port)
    except OSError:
        if args.port == 0:
            raise
        server, _token = create_server(port=0)

    actual_port = int(server.server_address[1])
    url = f"http://127.0.0.1:{actual_port}/"
    print(f"LumiWatt Patcher & Deployer running at {url}")
    print("Bound strictly to 127.0.0.1. Press Ctrl+C to stop.")

    if not args.no_open:
        webbrowser.open(url)

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping server...")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
