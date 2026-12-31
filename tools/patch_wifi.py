#!/usr/bin/env python3
"""Patch Wi-Fi credentials (and optional static IP) into a compiled LumiWatt ESP-01S .bin file.

Supports:
  - LUMIWATT_WIFI_V2 (168 bytes): SSID, password, device name, DHCP or static IPv4 + CRC32
  - LUMIWATT_WIFI_V1 (151 bytes): Legacy SSID, password, device name + CRC32 (DHCP only)

Recalculates the ESP8266 image XOR checksum byte after patching.
"""

from __future__ import annotations

import argparse
import ipaddress
import struct
import sys
import zlib
from pathlib import Path

MAGIC_V2 = b"LUMIWATT_WIFI_V2"
BLOCK_FORMAT_V2 = "<16s33s65s33sB4s4s4s4sI"
BLOCK_SIZE_V2 = struct.calcsize(BLOCK_FORMAT_V2)
assert BLOCK_SIZE_V2 == 168

MAGIC_V1 = b"LUMIWATT_WIFI_V1"
BLOCK_FORMAT_V1 = "<16s33s65s33sI"
BLOCK_SIZE_V1 = struct.calcsize(BLOCK_FORMAT_V1)
assert BLOCK_SIZE_V1 == 151

DEFAULT_SUBNET = "255.255.255.0"
ZERO_IP = b"\x00\x00\x00\x00"
BROADCAST_IP = b"\xff\xff\xff\xff"


def find_provisioning_block(data: bytes) -> tuple[int, int]:
    """Return (offset, version) where version is 2 for V2 or 1 for legacy V1."""
    for version, magic, size in ((2, MAGIC_V2, BLOCK_SIZE_V2), (1, MAGIC_V1, BLOCK_SIZE_V1)):
        idx = data.find(magic)
        if idx != -1:
            second = data.find(magic, idx + 1)
            if second != -1:
                raise ValueError(f"Multiple {magic.decode()} markers found in binary")
            if idx + size > len(data):
                raise ValueError(f"{magic.decode()} block truncated at end of binary")
            return idx, version
    raise ValueError("LUMIWATT_WIFI_V2 / V1 block not found in firmware binary")


def find_provisioning_offset(data: bytes) -> int:
    off, _ver = find_provisioning_block(data)
    return off


def esp8266_image_checksum_info(data: bytes) -> tuple[int, int, int] | None:
    """Return (checksum_offset, computed_xor, stored_xor) for the app image.

    PlatformIO's ESP8266 firmware.bin places the 4 KB eboot bootloader at 0x0000
    and the application 0xE9 image at 0x1000. Falls back to 0x0000 for raw images.
    """
    base = 0x1000 if (len(data) > 0x1010 and data[0x1000] == 0xE9) else 0x0000
    if len(data) < base + 16 or data[base] != 0xE9:
        return None
    segments = data[base + 1]
    pos = base + 8
    xor = 0xEF
    for _ in range(segments):
        if pos + 8 > len(data):
            return None
        _load_addr, seg_len = struct.unpack_from("<II", data, pos)
        pos += 8
        if pos + seg_len > len(data):
            return None
        for b in data[pos:pos + seg_len]:
            xor ^= b
        pos += seg_len
    rel_pos = pos - base
    pad_end = (rel_pos + 16) & ~15
    csum_off = base + pad_end - 1
    if csum_off >= len(data):
        return None
    return csum_off, xor, data[csum_off]


def encode_field(value: str, max_bytes: int, label: str) -> bytes:
    raw = value.encode("utf-8")
    if len(raw) > max_bytes:
        raise ValueError(f"{label} exceeds {max_bytes} UTF-8 bytes ({len(raw)} given)")
    return raw.ljust(max_bytes + 1, b"\x00")


def parse_ipv4(value: str, label: str) -> bytes:
    try:
        return ipaddress.IPv4Address(value.strip()).packed
    except Exception as exc:
        raise ValueError(f"Invalid IPv4 address for {label}: {value!r}") from exc


def format_ipv4(raw: bytes) -> str:
    return str(ipaddress.IPv4Address(raw))


def patch_binary(
    data: bytes,
    ssid: str,
    password: str,
    device_name: str = "",
    static_ip: bool = False,
    ip: str = "",
    gateway: str = "",
    subnet: str = DEFAULT_SUBNET,
    dns: str = "",
) -> bytes:
    if not ssid:
        raise ValueError("SSID must not be empty")
    buf = bytearray(data)
    off, version = find_provisioning_block(data)

    ssid_b = encode_field(ssid, 32, "SSID")
    pass_b = encode_field(password, 64, "Password")
    name_b = encode_field(device_name, 32, "Device name")

    if version == 1:
        if static_ip:
            raise ValueError("Static IP requires LUMIWATT_WIFI_V2 firmware")
        payload = MAGIC_V1 + ssid_b + pass_b + name_b
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        block = payload + struct.pack("<I", crc)
        assert len(block) == BLOCK_SIZE_V1
        buf[off:off + BLOCK_SIZE_V1] = block
    else:
        if static_ip:
            ip_b = parse_ipv4(ip, "IP")
            gw_b = parse_ipv4(gateway, "Gateway")
            sn_b = parse_ipv4(subnet or DEFAULT_SUBNET, "Subnet")
            dns_b = parse_ipv4(dns, "DNS") if dns.strip() else gw_b
            if ip_b in (ZERO_IP, BROADCAST_IP):
                raise ValueError("Static IP must not be 0.0.0.0 or 255.255.255.255")
            if gw_b == ZERO_IP:
                raise ValueError("Gateway must not be 0.0.0.0")
            if sn_b == ZERO_IP:
                raise ValueError("Subnet must not be 0.0.0.0")
            static_flag = b"\x01"
        else:
            static_flag = b"\x00"
            ip_b = ZERO_IP
            gw_b = ZERO_IP
            sn_b = parse_ipv4(DEFAULT_SUBNET, "Subnet")
            dns_b = ZERO_IP

        payload = MAGIC_V2 + ssid_b + pass_b + name_b + static_flag + ip_b + gw_b + sn_b + dns_b
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        block = payload + struct.pack("<I", crc)
        assert len(block) == BLOCK_SIZE_V2
        buf[off:off + BLOCK_SIZE_V2] = block

    info = esp8266_image_checksum_info(bytes(buf))
    if info is not None:
        csum_off, computed_xor, _stored = info
        buf[csum_off] = computed_xor
    return bytes(buf)


def verify_binary(data: bytes) -> dict:
    off, version = find_provisioning_block(data)
    if version == 2:
        magic, ssid_b, pass_b, name_b, static_flag, ip_b, gw_b, sn_b, dns_b, stored_crc = (
            struct.unpack_from(BLOCK_FORMAT_V2, data, off)
        )
        calc_crc = zlib.crc32(data[off:off + BLOCK_SIZE_V2 - 4]) & 0xFFFFFFFF
        result: dict = {
            "version": "V2",
            "offset": off,
            "magic_ok": magic == MAGIC_V2,
            "ssid": ssid_b.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
            "password_set": pass_b[0] != 0,
            "device_name": name_b.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
            "wifi_static_ip": bool(static_flag),
            "ip": format_ipv4(ip_b),
            "gateway": format_ipv4(gw_b),
            "subnet": format_ipv4(sn_b),
            "dns": format_ipv4(dns_b),
            "block_crc_ok": stored_crc == calc_crc,
            "stored_crc": f"0x{stored_crc:08X}",
            "calc_crc": f"0x{calc_crc:08X}",
        }
    else:
        magic, ssid_b, pass_b, name_b, stored_crc = struct.unpack_from(BLOCK_FORMAT_V1, data, off)
        calc_crc = zlib.crc32(data[off:off + BLOCK_SIZE_V1 - 4]) & 0xFFFFFFFF
        result = {
            "version": "V1",
            "offset": off,
            "magic_ok": magic == MAGIC_V1,
            "ssid": ssid_b.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
            "password_set": pass_b[0] != 0,
            "device_name": name_b.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
            "block_crc_ok": stored_crc == calc_crc,
            "stored_crc": f"0x{stored_crc:08X}",
            "calc_crc": f"0x{calc_crc:08X}",
        }

    info = esp8266_image_checksum_info(data)
    if info is not None:
        csum_off, computed_xor, stored_xor = info
        result["esp_checksum_offset"] = csum_off
        result["esp_checksum_ok"] = (computed_xor == stored_xor)
        result["esp_checksum_stored"] = f"0x{stored_xor:02X}"
        result["esp_checksum_calc"] = f"0x{computed_xor:02X}"
    else:
        result["esp_checksum_ok"] = None
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description="Patch Wi-Fi credentials into LumiWatt firmware .bin")
    parser.add_argument("input", type=Path, help="Input firmware .bin")
    parser.add_argument("--ssid", help="Home Wi-Fi SSID (max 32 UTF-8 bytes)")
    parser.add_argument("--password", default="", help="Home Wi-Fi password (max 64 UTF-8 bytes)")
    parser.add_argument("--name", default="", help="Optional device name (max 32 UTF-8 bytes)")
    parser.add_argument("--ip", default="", help="Static IPv4 address (enables static IP mode)")
    parser.add_argument("--gateway", default="", help="Static IPv4 gateway (required with --ip)")
    parser.add_argument("--subnet", default=DEFAULT_SUBNET, help="Static IPv4 subnet mask (default: 255.255.255.0)")
    parser.add_argument("--dns", default="", help="Optional static IPv4 DNS (default: gateway)")
    parser.add_argument("--output", type=Path, help="Output .bin path")
    parser.add_argument("--verify", action="store_true", help="Verify block CRC32 and ESP8266 checksum")
    args = parser.parse_args()

    raw = args.input.read_bytes()
    if args.verify:
        res = verify_binary(raw)
        print(res)
        ok = res["magic_ok"] and res["block_crc_ok"] and (res["esp_checksum_ok"] in (True, None))
        return 0 if ok else 1

    if not args.ssid:
        parser.error("--ssid is required unless --verify is used")

    static_ip = bool(args.ip.strip())
    if static_ip and not args.gateway.strip():
        parser.error("--gateway is required when --ip is specified")

    patched = patch_binary(
        raw,
        args.ssid,
        args.password,
        args.name,
        static_ip=static_ip,
        ip=args.ip,
        gateway=args.gateway,
        subnet=args.subnet,
        dns=args.dns,
    )
    out = args.output or args.input.with_name(f"{args.input.stem}-patched.bin")
    out.write_bytes(patched)
    print(f"Patched firmware saved to {out} ({len(patched)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
