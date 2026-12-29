#!/usr/bin/env python3
"""Patch Wi-Fi credentials directly into a compiled LumiWatt ESP-01S .bin file.

Updates the packed 151-byte LUMIWATT_WIFI_V1 ProvisioningBlock (CRC32)
and recalculates the ESP8266 image XOR checksum byte.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

MAGIC = b"LUMIWATT_WIFI_V1"
BLOCK_FORMAT = "<16s33s65s33sI"
BLOCK_SIZE = struct.calcsize(BLOCK_FORMAT)
assert BLOCK_SIZE == 151


def find_provisioning_offset(data: bytes) -> int:
    idx = data.find(MAGIC)
    if idx == -1:
        raise ValueError("LUMIWATT_WIFI_V1 block not found in firmware binary")
    second = data.find(MAGIC, idx + 1)
    if second != -1:
        raise ValueError("Multiple LUMIWATT_WIFI_V1 markers found in binary")
    if idx + BLOCK_SIZE > len(data):
        raise ValueError("LUMIWATT_WIFI_V1 block truncated at end of binary")
    return idx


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


def patch_binary(data: bytes, ssid: str, password: str, device_name: str = "") -> bytes:
    if not ssid:
        raise ValueError("SSID must not be empty")
    buf = bytearray(data)
    off = find_provisioning_offset(data)

    magic_b = MAGIC
    ssid_b = encode_field(ssid, 32, "SSID")
    pass_b = encode_field(password, 64, "Password")
    name_b = encode_field(device_name, 32, "Device name")
    payload = magic_b + ssid_b + pass_b + name_b
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    block = payload + struct.pack("<I", crc)
    assert len(block) == BLOCK_SIZE

    buf[off:off + BLOCK_SIZE] = block

    info = esp8266_image_checksum_info(bytes(buf))
    if info is not None:
        csum_off, computed_xor, _stored = info
        buf[csum_off] = computed_xor
    return bytes(buf)


def verify_binary(data: bytes) -> dict:
    off = find_provisioning_offset(data)
    magic, ssid_b, pass_b, name_b, stored_crc = struct.unpack_from(BLOCK_FORMAT, data, off)
    calc_crc = zlib.crc32(data[off:off + BLOCK_SIZE - 4]) & 0xFFFFFFFF
    result = {
        "offset": off,
        "magic_ok": magic == MAGIC,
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

    patched = patch_binary(raw, args.ssid, args.password, args.name)
    out = args.output or args.input.with_name(f"{args.input.stem}-patched.bin")
    out.write_bytes(patched)
    print(f"Patched firmware saved to {out} ({len(patched)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
