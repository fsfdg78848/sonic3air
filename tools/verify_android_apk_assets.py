#!/usr/bin/env python3
"""Verify that a built S3AIR APK contains the required runtime data packages."""

from __future__ import annotations

import argparse
import struct
import sys
import zipfile
from pathlib import Path

REQUIRED_ASSETS = (
    "assets/config.json",
    "assets/data/enginedata.bin",
    "assets/data/gamedata.bin",
    "assets/data/audiodata.bin",
    "assets/data/scripts.bin",
    "assets/data/metadata.json",
)
REQUIRED_NATIVE_LIBRARIES = (
    "lib/arm64-v8a/libmain.so",
    "lib/arm64-v8a/libSDL2.so",
)
PACKAGE_FILES = (
    "assets/data/enginedata.bin",
    "assets/data/gamedata.bin",
    "assets/data/audiodata.bin",
)
PACKAGE_HEADER = struct.Struct("<4sIIII")


def fail(message: str) -> None:
    raise ValueError(message)


def inspect_package(name: str, content: bytes) -> tuple[int, int]:
    if len(content) < PACKAGE_HEADER.size:
        fail(f"{name}: file is shorter than the OPCK package header")

    signature, format_version, content_version, table_size, entry_count = (
        PACKAGE_HEADER.unpack_from(content)
    )
    if signature != b"OPCK":
        fail(f"{name}: invalid package signature {signature!r}; expected b'OPCK'")
    if format_version != 3:
        fail(f"{name}: unsupported OPCK format version {format_version}; expected 3")
    if entry_count <= 0:
        fail(f"{name}: package contains no entries")
    if table_size <= 0 or PACKAGE_HEADER.size + table_size > len(content):
        fail(f"{name}: invalid entry table size {table_size}")

    return content_version, entry_count


def verify(apk_path: Path) -> None:
    if not apk_path.is_file() or apk_path.stat().st_size == 0:
        fail(f"APK does not exist or is empty: {apk_path}")

    try:
        with zipfile.ZipFile(apk_path, "r") as apk:
            bad_entry = apk.testzip()
            if bad_entry is not None:
                fail(f"APK ZIP integrity check failed at: {bad_entry}")

            infos = {info.filename: info for info in apk.infolist()}
            missing = [name for name in REQUIRED_ASSETS if name not in infos]
            missing.extend(name for name in REQUIRED_NATIVE_LIBRARIES if name not in infos)
            if missing:
                fail("APK is missing required runtime files:\n  - " + "\n  - ".join(missing))

            for name in REQUIRED_ASSETS:
                if infos[name].file_size <= 0:
                    fail(f"APK contains an empty required asset: {name}")

            package_info: list[tuple[str, int, int, int]] = []
            for name in PACKAGE_FILES:
                content = apk.read(name)
                version, entries = inspect_package(name, content)
                package_info.append((name, len(content), version, entries))

            if "assets/data/audioremaster.bin" in infos:
                print("NOTE: audioremaster.bin is present; the official Android mastering flow omits it.")

            print(f"APK: {apk_path}")
            print(f"APK size: {apk_path.stat().st_size:,} bytes")
            print("Required runtime assets: OK")
            print("Required ARM64 native libraries: OK")
            for name, size, version, entries in package_info:
                print(
                    f"{name}: {size:,} bytes; OPCK format 3; "
                    f"content version {version}; {entries} entries"
                )
            print(f"{REQUIRED_ASSETS[0]}: {infos[REQUIRED_ASSETS[0]].file_size:,} bytes")
            print("APK runtime asset verification passed.")
    except zipfile.BadZipFile as exc:
        fail(f"Not a valid APK/ZIP file: {exc}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path, help="APK file to inspect")
    args = parser.parse_args()
    try:
        verify(args.apk)
    except (OSError, ValueError, struct.error, RuntimeError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
