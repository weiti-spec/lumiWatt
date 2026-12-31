#!/usr/bin/env python3
"""Automated tests for patch_wifi.py, wifi-patcher.html (i18n/structure), and patcher_server.py."""

from __future__ import annotations

import base64
import http.client
import json
import re
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_BIN = ROOT / ".pio" / "build" / "esp01s_de" / "firmware.bin"
PATCHER = ROOT / "tools" / "patch_wifi.py"
PATCHER_HTML = ROOT / "tools" / "wifi-patcher.html"

sys.path.insert(0, str(ROOT / "tools"))
import patcher_server  # noqa: E402

LANGS = ("de", "en", "fr", "es", "it")


def test_patch_wifi_cli() -> None:
    if not SRC_BIN.exists():
        raise RuntimeError(f"build {SRC_BIN} first")

    with tempfile.TemporaryDirectory() as tmp:
        out_bin = Path(tmp) / "lumiwatt-de-patched.bin"
        subprocess.run(
            [
                sys.executable, str(PATCHER), str(SRC_BIN),
                "--ssid", "TestWLAN", "--password", "SuperSecret123",
                "--name", "Kellerzaehler", "--output", str(out_bin),
            ],
            check=True,
        )
        res = subprocess.run(
            [sys.executable, str(PATCHER), str(out_bin), "--verify"],
            check=True, capture_output=True, text=True,
        )
        print(res.stdout.strip())
        if "'block_crc_ok': True" not in res.stdout:
            raise AssertionError("block CRC32 verification failed")
        if "'ssid': 'TestWLAN'" not in res.stdout:
            raise AssertionError("patched SSID mismatch")
        if "'device_name': 'Kellerzaehler'" not in res.stdout:
            raise AssertionError("patched device name mismatch")
        if "'wifi_static_ip': False" not in res.stdout:
            raise AssertionError("DHCP mode flag mismatch")

        out_static = Path(tmp) / "lumiwatt-de-static.bin"
        subprocess.run(
            [
                sys.executable, str(PATCHER), str(SRC_BIN),
                "--ssid", "TestWLAN", "--password", "SuperSecret123",
                "--name", "Kellerzaehler",
                "--ip", "192.168.178.55", "--gateway", "192.168.178.1",
                "--subnet", "255.255.255.0", "--dns", "1.1.1.1",
                "--output", str(out_static),
            ],
            check=True,
        )
        res_s = subprocess.run(
            [sys.executable, str(PATCHER), str(out_static), "--verify"],
            check=True, capture_output=True, text=True,
        )
        print(res_s.stdout.strip())
        for needle in (
            "'version': 'V2'",
            "'block_crc_ok': True",
            "'esp_checksum_ok': True",
            "'wifi_static_ip': True",
            "'ip': '192.168.178.55'",
            "'gateway': '192.168.178.1'",
            "'subnet': '255.255.255.0'",
            "'dns': '1.1.1.1'",
        ):
            if needle not in res_s.stdout:
                raise AssertionError(f"static IP verify missing {needle}")
    print("OK: patch_wifi.py (DHCP + Static IP V2) verified against real esp01s_de firmware.bin")


def test_html_i18n_and_structure() -> None:
    html = PATCHER_HTML.read_text(encoding="utf-8")

    match = re.search(
        r'<script\s+type="application/json"\s+id="i18n-data">\s*(.*?)\s*</script>',
        html,
        re.DOTALL,
    )
    if not match:
        raise AssertionError("Missing <script type='application/json' id='i18n-data'> in wifi-patcher.html")

    bundles = json.loads(match.group(1))
    missing_langs = [lang for lang in LANGS if lang not in bundles]
    if missing_langs:
        raise AssertionError(f"Missing languages in wifi-patcher.html: {missing_langs}")

    base_keys = set(bundles["en"].keys())
    for lang in LANGS:
        data = bundles[lang]
        empty = [k for k, v in data.items() if not isinstance(v, str) or not v.strip()]
        if empty:
            raise AssertionError(f"Empty i18n values in {lang}: {empty}")
        keys = set(data.keys())
        missing = sorted(base_keys - keys)
        extra = sorted(keys - base_keys)
        if missing or extra:
            raise AssertionError(f"i18n key mismatch in {lang}: missing={missing} extra={extra}")

    attr_keys = set(re.findall(r'data-i18n(?:-[a-z]+)?="([^"]+)"', html))
    missing_refs = sorted(attr_keys - base_keys)
    if missing_refs:
        raise AssertionError(f"wifi-patcher.html references missing i18n keys: {missing_refs}")

    # Ensure no nested <form> elements
    depth = 0
    for tag in re.finditer(r"</?form\b", html, re.IGNORECASE):
        if tag.group(0).startswith("</"):
            depth -= 1
            if depth < 0:
                raise AssertionError("Unmatched </form> tag in wifi-patcher.html")
        else:
            depth += 1
            if depth > 1:
                raise AssertionError("Nested <form> element detected in wifi-patcher.html")
    if depth != 0:
        raise AssertionError("Unclosed <form> tag in wifi-patcher.html")

    print(f"OK: wifi-patcher.html i18n ({len(LANGS)} langs, {len(base_keys)} keys) & form structure verified")


def test_patcher_server() -> None:
    # Unit tests for validate_tasmota_host
    assert patcher_server.validate_tasmota_host("192.168.1.50") == ("192.168.1.50", 80)
    assert patcher_server.validate_tasmota_host("http://tasmota.local:8080") == ("tasmota.local", 8080)
    assert patcher_server.validate_tasmota_host("192.168.4.1/") == ("192.168.4.1", 80)
    for bad in (
        "",
        "https://192.168.1.50",
        "user:pass@192.168.1.50",
        "192.168.1.50/path",
        "192.168.1.50?x=1",
        "192.168.1.50\r\nEvil: 1",
        "192.168.1.50:99999",
    ):
        try:
            patcher_server.validate_tasmota_host(bad)
            raise AssertionError(f"validate_tasmota_host should have rejected {bad!r}")
        except ValueError:
            pass

    # Unit tests for response classifier
    assert patcher_server.classify_tasmota_upload_response(200, "Upload Successful - Restarting") == (True, "ok")
    assert patcher_server.classify_tasmota_upload_response(200, "Upload Failed: Not enough space") == (False, "not_enough_space")
    assert patcher_server.classify_tasmota_upload_response(200, "Nicht genügend Speicher") == (False, "not_enough_space")
    assert patcher_server.classify_tasmota_upload_response(401, "Unauthorized") == (False, "auth_required")
    assert patcher_server.classify_tasmota_upload_response(200, "Upload Failed: invalid image") == (False, "upload_failed")

    # Integration tests with mock Tasmota server
    mock_state = {"mode": "ok", "last_referer": None, "last_auth": None, "last_body": b""}

    class MockTasmotaHandler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: object) -> None:  # noqa: A002
            return

        def do_GET(self) -> None:  # noqa: N802
            if self.path.startswith("/cm?cmnd=Status%202"):
                payload = json.dumps({
                    "StatusFWR": {
                        "Version": "14.3.0(tasmota)",
                        "Hardware": "ESP8266EX",
                        "Core": "2_7_6",
                    }
                }).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(payload)))
                self.end_headers()
                self.wfile.write(payload)
                return
            self.send_response(404)
            self.end_headers()

        def do_POST(self) -> None:  # noqa: N802
            length = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(length)
            mock_state["last_referer"] = self.headers.get("Referer")
            mock_state["last_auth"] = self.headers.get("Authorization")
            mock_state["last_body"] = body

            if mock_state["mode"] == "auth":
                self.send_response(401)
                self.send_header("Content-Length", "12")
                self.end_headers()
                self.wfile.write(b"Unauthorized")
                return
            if mock_state["mode"] == "space":
                msg = b"<html><body>Upload Failed: Not enough space</body></html>"
                self.send_response(200)
                self.send_header("Content-Length", str(len(msg)))
                self.end_headers()
                self.wfile.write(msg)
                return

            msg = b"<html><body>Upload Successful - Restarting</body></html>"
            self.send_response(200)
            self.send_header("Content-Length", str(len(msg)))
            self.end_headers()
            self.wfile.write(msg)

    mock_srv = ThreadingHTTPServer(("127.0.0.1", 0), MockTasmotaHandler)
    mock_port = int(mock_srv.server_address[1])
    mock_thread = threading.Thread(target=mock_srv.serve_forever, daemon=True)
    mock_thread.start()

    app_srv, token = patcher_server.create_server(port=0)
    app_port = int(app_srv.server_address[1])
    app_thread = threading.Thread(target=app_srv.serve_forever, daemon=True)
    app_thread.start()

    try:
        conn = http.client.HTTPConnection("127.0.0.1", app_port, timeout=10)
        # 1) GET /
        conn.request("GET", "/", headers={"Host": f"127.0.0.1:{app_port}"})
        r = conn.getresponse()
        page = r.read().decode("utf-8")
        assert r.status == 200 and "LUMIWATT_WIFI_V2" in page

        # 2) GET /api/capabilities
        conn.request("GET", "/api/capabilities", headers={"Host": f"127.0.0.1:{app_port}"})
        r = conn.getresponse()
        caps = json.loads(r.read().decode("utf-8"))
        assert r.status == 200 and caps["server"] is True and caps["token"] == token

        # 3) Missing CSRF token -> 403
        conn.request(
            "POST", "/api/tasmota-upload", body=b"\xe9\x00\x00\x00",
            headers={
                "Host": f"127.0.0.1:{app_port}",
                "X-Tasmota-Host": f"127.0.0.1:{mock_port}",
                "Content-Length": "4",
            },
        )
        r = conn.getresponse()
        r.read()
        assert r.status == 403
        conn.close()

        # 4) Bad firmware magic -> 400 invalid_firmware
        conn = http.client.HTTPConnection("127.0.0.1", app_port, timeout=10)
        conn.request(
            "POST", "/api/tasmota-upload", body=b"NOTBIN",
            headers={
                "Host": f"127.0.0.1:{app_port}",
                "X-Patcher-Token": token,
                "X-Tasmota-Host": f"127.0.0.1:{mock_port}",
                "Content-Length": "6",
            },
        )
        r = conn.getresponse()
        bad = json.loads(r.read().decode("utf-8"))
        assert r.status == 400 and bad["code"] == "invalid_firmware"
        conn.close()

        # 5) POST /api/tasmota-check
        conn = http.client.HTTPConnection("127.0.0.1", app_port, timeout=10)
        check_body = json.dumps({"host": f"127.0.0.1:{mock_port}"}).encode("utf-8")
        conn.request(
            "POST", "/api/tasmota-check", body=check_body,
            headers={
                "Host": f"127.0.0.1:{app_port}",
                "X-Patcher-Token": token,
                "Content-Type": "application/json",
                "Content-Length": str(len(check_body)),
            },
        )
        r = conn.getresponse()
        chk = json.loads(r.read().decode("utf-8"))
        assert r.status == 200 and chk["ok"] is True and chk["version"] == "14.3.0(tasmota)"

        # 6) Upload real firmware.bin (success)
        fw_bytes = SRC_BIN.read_bytes()
        expected_auth = "Basic " + base64.b64encode(b"admin:secret").decode("ascii")
        upload_headers = {
            "Host": f"127.0.0.1:{app_port}",
            "X-Patcher-Token": token,
            "X-Tasmota-Host": f"127.0.0.1:{mock_port}",
            "X-Tasmota-Auth": expected_auth,
            "X-Firmware-Name": "lumiwatt-de.bin",
            "Content-Type": "application/octet-stream",
            "Content-Length": str(len(fw_bytes)),
        }
        mock_state["mode"] = "ok"
        conn.request("POST", "/api/tasmota-upload", body=fw_bytes, headers=upload_headers)
        r = conn.getresponse()
        res_ok = json.loads(r.read().decode("utf-8"))
        assert r.status == 200 and res_ok["ok"] is True and res_ok["code"] == "ok"
        assert mock_state["last_referer"] == f"http://127.0.0.1:{mock_port}/up"
        assert mock_state["last_auth"] == expected_auth
        assert b'name="u2"' in mock_state["last_body"]
        assert fw_bytes in mock_state["last_body"]

        # 7) HTTP 200 space error
        mock_state["mode"] = "space"
        conn.request("POST", "/api/tasmota-upload", body=fw_bytes, headers=upload_headers)
        r = conn.getresponse()
        res_sp = json.loads(r.read().decode("utf-8"))
        assert r.status == 200 and res_sp["ok"] is False and res_sp["code"] == "not_enough_space"

        # 8) HTTP 401 auth_required
        mock_state["mode"] = "auth"
        conn.request("POST", "/api/tasmota-upload", body=fw_bytes, headers=upload_headers)
        r = conn.getresponse()
        res_au = json.loads(r.read().decode("utf-8"))
        assert r.status == 200 and res_au["ok"] is False and res_au["code"] == "auth_required"

        conn.close()
    finally:
        app_srv.shutdown()
        app_srv.server_close()
        mock_srv.shutdown()
        mock_srv.server_close()

    print("OK: patcher_server.py host validation, CSRF, mock Tasmota check & upload verified")


def main() -> int:
    test_patch_wifi_cli()
    test_html_i18n_and_structure()
    test_patcher_server()
    return 0


if __name__ == "__main__":
    sys.exit(main())
