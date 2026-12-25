#!/usr/bin/env python3
"""Inspect RSDKv4 Act*.bin and StageConfig.bin files from an input ZIP.

This is a source-analysis/conversion-preparation tool. It does not emit an
S3AIR-compatible level binary: the RSDKv4 and S3AIR layout/object encodings
and runtime behavior must be converted separately.
"""
from __future__ import annotations

import argparse
import collections
import json
import struct
import zipfile
from dataclasses import dataclass
from pathlib import PurePosixPath
from typing import Any


class FormatError(ValueError):
    """Raised when an RSDKv4 file is truncated or internally inconsistent."""


@dataclass
class Reader:
    data: bytes
    pos: int = 0

    def take(self, size: int, label: str) -> bytes:
        if size < 0 or self.pos + size > len(self.data):
            raise FormatError(
                f"{label}: need {size} bytes at 0x{self.pos:x}, "
                f"but file ends at 0x{len(self.data):x}"
            )
        result = self.data[self.pos:self.pos + size]
        self.pos += size
        return result

    def u8(self, label: str) -> int:
        return self.take(1, label)[0]

    def u16(self, label: str) -> int:
        return struct.unpack("<H", self.take(2, label))[0]

    def i32(self, label: str) -> int:
        return struct.unpack("<i", self.take(4, label))[0]

    def sized_text(self, label: str) -> str:
        length = self.u8(label + " length")
        return self.take(length, label).decode("latin1")


def parse_stage_config(data: bytes) -> dict[str, Any]:
    """Parse StageConfig sequence used by RSDKv4 Scene::LoadStageFiles."""
    r = Reader(data)
    load_globals = r.u8("load globals")
    palette = r.take(0x20 * 3, "stage palette")
    sfx_count = r.u8("stage SFX count")
    sfx_names = [r.sized_text(f"SFX name {i}") for i in range(sfx_count)]
    sfx_files = [r.sized_text(f"SFX path {i}") for i in range(sfx_count)]
    object_count = r.u8("stage object count")
    object_names = [r.sized_text(f"object name {i}") for i in range(object_count)]
    script_paths = [r.sized_text(f"object script path {i}") for i in range(object_count)]
    if r.pos != len(data):
        raise FormatError(f"StageConfig.bin has {len(data) - r.pos} trailing bytes")
    return {
        "load_globals": bool(load_globals),
        "palette_rgb_entries": len(palette) // 3,
        "sfx": [{"name": n, "file": p} for n, p in zip(sfx_names, sfx_files)],
        "objects": [
            {"type_id": i + 1, "name": name, "script": script_paths[i]}
            for i, name in enumerate(object_names)
        ],
    }


OPTIONAL_FIELDS = (
    (0x0001, "state", "i32"),
    (0x0002, "direction", "u8"),
    (0x0004, "scale", "i32"),
    (0x0008, "rotation", "i32"),
    (0x0010, "draw_order", "u8"),
    (0x0020, "priority", "u8"),
    (0x0040, "alpha", "u8"),
    (0x0080, "animation", "u8"),
    (0x0100, "animation_speed", "i32"),
    (0x0200, "frame", "u8"),
    (0x0400, "ink_effect", "u8"),
    (0x0800, "value0", "i32"),
    (0x1000, "value1", "i32"),
    (0x2000, "value2", "i32"),
    (0x4000, "value3", "i32"),
)


def parse_act(data: bytes, object_names: dict[int, str] | None = None) -> dict[str, Any]:
    """Parse Act layout and variable-length object records, validating exact EOF."""
    r = Reader(data)
    title = r.sized_text("title card")
    active_layers = list(r.take(4, "active tile layers"))
    midpoint = r.u8("tile layer midpoint")
    width = r.u8("foreground width")
    r.take(1, "foreground width padding")
    height = r.u8("foreground height")
    r.take(1, "foreground height padding")
    if width == 0 or height == 0:
        raise FormatError(f"invalid foreground dimensions {width}x{height}")

    tile_count = width * height
    tilemap = [r.u16(f"tilemap entry {i}") for i in range(tile_count)]
    object_count = r.u16("object count")
    objects: list[dict[str, Any]] = []

    for index in range(object_count):
        attribs = r.u16(f"object {index} attribute flags")
        type_id = r.u8(f"object {index} type")
        property_value = r.u8(f"object {index} property")
        x_raw = r.i32(f"object {index} x")
        y_raw = r.i32(f"object {index} y")
        optional: dict[str, int] = {}
        for flag, name, kind in OPTIONAL_FIELDS:
            if attribs & flag:
                optional[name] = r.i32(f"object {index} {name}") if kind == "i32" else r.u8(f"object {index} {name}")
        objects.append({
            "index": index,
            "type_id": type_id,
            "type_name": (object_names or {}).get(type_id, f"Unknown type {type_id}"),
            "property": property_value,
            "x_fixed_16_16": x_raw,
            "y_fixed_16_16": y_raw,
            "x_pixels": x_raw / 65536.0,
            "y_pixels": y_raw / 65536.0,
            "attribute_flags": attribs,
            "optional": optional,
        })

    if r.pos != len(data):
        raise FormatError(f"Act file has {len(data) - r.pos} trailing bytes at 0x{r.pos:x}")

    tile_histogram = collections.Counter(tilemap)
    type_histogram = collections.Counter(obj["type_id"] for obj in objects)
    named_histogram = {
        (object_names or {}).get(type_id, f"Unknown type {type_id}"): count
        for type_id, count in sorted(type_histogram.items())
    }
    return {
        "title_card": title,
        "active_tile_layers": active_layers,
        "tile_layer_midpoint": midpoint,
        "foreground_chunks": {"width": width, "height": height, "cell_count": tile_count},
        "tile_ids": {"unique_count": len(tile_histogram), "histogram": dict(sorted(tile_histogram.items()))},
        "object_count": object_count,
        "object_type_histogram": named_histogram,
        "objects": objects,
        "bytes_consumed": r.pos,
    }


def discover_stage_prefix(archive: zipfile.ZipFile, stage_hint: str) -> str:
    candidates = []
    names = set(archive.namelist())
    for name in archive.namelist():
        path = PurePosixPath(name)
        if path.name != "StageConfig.bin" or path.parent.name != stage_hint:
            continue
        prefix = str(path.parent) + "/"
        if prefix + "Act1.bin" in names and prefix + "Act5.bin" in names:
            candidates.append(prefix)
    if len(candidates) != 1:
        raise FormatError(
            f"expected exactly one {stage_hint!r} stage directory "
            f"with Act1.bin..Act5.bin, found {len(candidates)}"
        )
    return candidates[0]


def analyze_zip(input_zip: str, stage_hint: str = "ChaotixBonus") -> tuple[dict[str, Any], dict[str, Any]]:
    with zipfile.ZipFile(input_zip) as archive:
        prefix = discover_stage_prefix(archive, stage_hint)
        config = parse_stage_config(archive.read(prefix + "StageConfig.bin"))
        names = {item["type_id"]: item["name"] for item in config["objects"]}
        acts = {}
        for act_id in range(1, 6):
            filename = prefix + f"Act{act_id}.bin"
            acts[str(act_id)] = parse_act(archive.read(filename), names)

        chunk_data = archive.read(prefix + "128x128Tiles.bin")
        if len(chunk_data) % 3:
            raise FormatError("128x128Tiles.bin is not divisible into 3-byte entries")
        entries = len(chunk_data) // 3
        if entries % 64:
            raise FormatError("128x128Tiles.bin entry count is not divisible by 64")
        report = {
            "format": "RSDKv4-ChaotixBonus-analysis-v1",
            "source_archive": PurePosixPath(input_zip).name,
            "stage_directory": prefix,
            "stage_config": config,
            "chunk_graphics": {
                "file": "128x128Tiles.bin",
                "bytes": len(chunk_data),
                "three_byte_tile_entries": entries,
                "chunks_of_8x8_entries": entries // 64,
            },
            "acts": {
                act_id: {key: value for key, value in parsed.items() if key != "objects"}
                for act_id, parsed in acts.items()
            },
            "porting_notes": [
                "Act maps are RSDKv4 16-bit chunk maps with variable-length object records.",
                "Object positions are signed 16.16 fixed-point pixel coordinates.",
                "The acts use custom 3D Block/Wall/Ring stage logic.",
                "This report is analysis only; it is not an S3AIR rawdata level export.",
            ],
        }
        return report, acts


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_zip", help="path to the original mod ZIP")
    parser.add_argument("--stage-hint", default="ChaotixBonus")
    parser.add_argument("--out", default="chaotix_bonus_analysis.json")
    parser.add_argument("--export-acts", help="optional directory for detailed per-Act JSON")
    args = parser.parse_args()

    report, detailed = analyze_zip(args.input_zip, args.stage_hint)
    with open(args.out, "w", encoding="utf-8") as stream:
        json.dump(report, stream, ensure_ascii=False, indent=2)
        stream.write("\n")

    if args.export_acts:
        from pathlib import Path
        target = Path(args.export_acts)
        target.mkdir(parents=True, exist_ok=True)
        for act_id, parsed in detailed.items():
            with (target / f"Act{act_id}.json").open("w", encoding="utf-8") as stream:
                json.dump(parsed, stream, ensure_ascii=False, indent=2)
                stream.write("\n")

    for act_id, summary in report["acts"].items():
        print(
            f"Act {act_id}: {summary['foreground_chunks']['width']}x"
            f"{summary['foreground_chunks']['height']} chunks, "
            f"{summary['object_count']} objects, "
            f"{summary['tile_ids']['unique_count']} unique chunk IDs"
        )
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
