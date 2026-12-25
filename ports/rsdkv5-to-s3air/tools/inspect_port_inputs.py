#!/usr/bin/env python3
"""Create a metadata-only inventory of supplied RSDK ZIP inputs."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import zipfile
from pathlib import PurePosixPath
from typing import Any


def inspect_mod_zip(path: str) -> dict[str, Any]:
    with zipfile.ZipFile(path) as archive:
        files = [item for item in archive.infolist() if not item.is_dir()]
        stage_groups: dict[str, dict[str, Any]] = {}
        scripts = []

        for item in files:
            path_parts = PurePosixPath(item.filename)
            parts = path_parts.parts

            if "Stages" in parts:
                index = parts.index("Stages")
                if len(parts) > index + 1:
                    key = "/".join(parts[:index + 2])
                    group = stage_groups.setdefault(key, {"files": [], "acts": []})
                    group["files"].append({"name": path_parts.name, "bytes": item.file_size})
                    if re.fullmatch(r"Act\d+\.bin", path_parts.name, re.IGNORECASE):
                        group["acts"].append(path_parts.name)

            if "/Scripts/" in item.filename and path_parts.suffix.lower() == ".txt":
                data = archive.read(item.filename)
                header = data[:800].decode("utf-8", "replace")
                match = re.search(r"Script Description:\s*(.+)", header)
                scripts.append({
                    "path": item.filename,
                    "bytes": item.file_size,
                    "description": match.group(1).strip() if match else None,
                })

        for group in stage_groups.values():
            group["acts"].sort()
            group["file_count"] = len(group["files"])

        return {
            "archive": path,
            "file_count": len(files),
            "uncompressed_bytes": sum(item.file_size for item in files),
            "stage_groups": stage_groups,
            "script_files": scripts,
            "file_manifest": [{"path": item.filename, "bytes": item.file_size} for item in files],
        }


def inspect_basepacks(path: str) -> list[dict[str, Any]]:
    result = []
    with zipfile.ZipFile(path) as archive:
        for item in archive.infolist():
            if item.is_dir():
                continue
            digest = hashlib.sha256()
            with archive.open(item) as stream:
                head = stream.read(24)
                digest.update(head)
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            result.append({
                "name": item.filename,
                "bytes": item.file_size,
                "header_hex": head.hex(),
                "magic_ascii": head[:8].decode("latin1", "replace"),
                "sha256": digest.hexdigest(),
            })
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mods", required=True, help="path to port.zip")
    parser.add_argument("--basepacks", required=True, help="path to v4.zip")
    parser.add_argument("--out", default="inventory.json")
    args = parser.parse_args()

    report = {
        "format": "S3AIR-RSDK-port-inventory-v1",
        "mods": inspect_mod_zip(args.mods),
        "basepacks": inspect_basepacks(args.basepacks),
        "note": "Metadata only; original game/mod content is not copied.",
    }
    with open(args.out, "w", encoding="utf-8") as output:
        json.dump(report, output, ensure_ascii=False, indent=2)
        output.write("\n")
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
