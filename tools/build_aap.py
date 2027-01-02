"""Install the build tools locally, compile AAP, validate and export the OTA image.

Run from a normal Windows terminal: python ./tools\build_aap.py
This script never changes networking, connects to a device, or uploads firmware.
"""
from __future__ import annotations

import hashlib
import gzip
import os
from pathlib import Path
import secrets
import re
import shutil
import struct
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
VENV = ROOT / ".venv"
PYTHON = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
HEADER = ROOT / "include" / "aap_device.h"
PUBLIC = "--public" in sys.argv[1:]
BUILD = ROOT / ".pio" / ("public-build" if PUBLIC else "build")
OUTPUT = BUILD / "aap_ultra" / "firmware.bin"
version_match = re.search(rb'^#define AAP_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"', (ROOT / 'src' / 'main.cpp').read_bytes(), re.M)
if version_match is None:
    raise RuntimeError("Cannot determine firmware version")
VERSION = version_match[1].decode('ascii')
DIST = (ROOT / "dist" / "public" / f"AAP-{VERSION}-public.bin" if PUBLIC else ROOT / "dist" / f"AAP-{VERSION}.bin")
PIO_VERSION = "6.1.19"
MAX_OTA_IMAGE = 1_044_464


def run(*args: str, env: dict[str, str] | None = None) -> None:
    subprocess.run(args, cwd=ROOT, env=env, check=True)


def validate_image(data: bytes) -> None:
    if not 4120 <= len(data) <= MAX_OTA_IMAGE:
        raise ValueError(f"Unexpected OTA image size: {len(data)} bytes")
    if data[0] != 0xE9 or data[4096] != 0xE9:
        raise ValueError("Not a plain ESP8266 app BIN")
    entry = struct.unpack_from("<I", data, 4)[0]
    if not 0x40100000 <= entry <= 0x4010FFFF:
        raise ValueError("Wrong ESP8266 boot entry point")
    size_field, expected_crc = struct.unpack_from("<II", data, 4112)
    if size_field != len(data):
        raise ValueError(f"ESP8266 image length field mismatch: {size_field} != {len(data)}")
    # ESP8266 eboot uses an MSB-first CRC-32 with an initial value of all ones.
    crc = 0xFFFFFFFF
    table = []
    for i in range(256):
        value = i << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04C11DB7 if value & 0x80000000 else 0)) & 0xFFFFFFFF
        table.append(value)
    for offset, byte in enumerate(data):
        if 4112 <= offset < 4120:
            byte = 0
        crc = ((crc << 8) & 0xFFFFFFFF) ^ table[(crc >> 24) ^ byte]
    if crc != expected_crc:
        raise ValueError(f"ESP8266 image CRC mismatch: {crc:08X} != {expected_crc:08X}")


def check_layout(elf: Path) -> None:
    # pyelftools ships with PlatformIO in the project virtual environment.
    script = """
import sys
from elftools.elf.elffile import ELFFile
expected={"_FS_start":0x40400000, "_FS_end":0x405fa000, "_EEPROM_start":0x405fb000, "_FS_block":8192, "_FS_page":256}
with open(sys.argv[1],"rb") as f:
    table=ELFFile(f).get_section_by_name(".symtab")
    actual={s.name:s["st_value"] for s in table.iter_symbols() if s.name in expected}
if actual!=expected:
    raise SystemExit("Unexpected flash layout. Do not upload. "+str(actual))
print("Verified OTA area, LittleFS bounds and EEPROM address")
"""
    run(str(PYTHON), "-c", script, str(elf))


def main() -> None:
    from pack_web import pack
    pack()
    print("GeekMagic SmallTV Ultra AAP Custom Firmware - local build", flush=True)
    if not PYTHON.is_file():
        run(sys.executable, "-m", "venv", str(VENV))
    # Avoid an unnecessary network request when the pinned version is installed.
    installed = subprocess.run([str(PYTHON), "-c", "import importlib.metadata as m; print(m.version('platformio'))"], capture_output=True, text=True)
    if installed.returncode or installed.stdout.strip() != PIO_VERSION:
        run(str(PYTHON), "-m", "pip", "install", "--disable-pip-version-check", f"platformio=={PIO_VERSION}")
    if not PUBLIC and not HEADER.exists():
        HEADER.parent.mkdir(parents=True, exist_ok=True)
        HEADER.write_text(f'#pragma once\nconstexpr char DEVICE_PASSWORD[] = "{secrets.token_hex(7)}";\n', encoding="ascii")
    if not PUBLIC and not re.search(rb'^constexpr char DEVICE_PASSWORD\[\] = "[!-~]{8,63}";',HEADER.read_bytes(),re.M):
        raise ValueError("Check local include/aap_device.h password declaration")
    env = os.environ.copy()
    env["PLATFORMIO_CORE_DIR"] = str(ROOT / ".platformio")
    if PUBLIC:
        env["PLATFORMIO_BUILD_DIR"] = str(BUILD)
        env["PLATFORMIO_BUILD_FLAGS"] = "-DAAP_PUBLIC_BUILD=1"
    run(str(PYTHON), "-m", "platformio", "run", "-e", "aap_ultra", env=env)
    check_layout(OUTPUT.with_suffix(".elf"))
    data = OUTPUT.read_bytes()
    if PUBLIC != (b"AAP PUBLIC BUILD" in data):
        raise ValueError("Unexpected image type")
    if PUBLIC and HEADER.exists():
        secret = re.search(rb'DEVICE_PASSWORD\[\]\s*=\s*"([^"]+)"', HEADER.read_bytes())
        if not secret or secret[1] + b"\0" in data:
            raise ValueError("Cannot verify isolation of private password")
    validate_image(data)
    DIST.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(OUTPUT, DIST)
    digest = hashlib.sha256(data).hexdigest()
    DIST.with_suffix(".bin.sha256").write_text(f"{digest}  {DIST.name}\n", encoding="ascii")
    print(f"\nBuilt and validated: {DIST}\nSize: {len(data)} bytes\nSHA-256: {digest}", flush=True)
    compressed = gzip.compress(data, compresslevel=9, mtime=0)
    restored = gzip.decompress(compressed)
    if restored != data:
        raise ValueError("Compressed OTA round-trip mismatch")
    validate_image(restored)
    gz = DIST.with_suffix(".bin.gz")
    gz.write_bytes(compressed)
    gz_digest = hashlib.sha256(compressed).hexdigest()
    gz.with_suffix(".gz.sha256").write_text(f"{gz_digest}  {gz.name}\n", encoding="ascii")
    print(f"Compressed OTA: {gz}\nSize: {len(compressed)} bytes\nSHA-256: {gz_digest}", flush=True)
    print("No upload was performed. Keep the local device password file private.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"BUILD FAILED: {exc}\nDo not flash an old/test image.", file=sys.stderr)
        raise SystemExit(1)
