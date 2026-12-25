#!/usr/bin/env python3
"""Decode RSDKv4 128x128 chunk descriptors referenced by Chaotix Bonus Acts."""
from __future__ import annotations

import argparse
import collections
import json
import zipfile
from pathlib import PurePosixPath
from typing import Any

from parse_rsdkv4_act import FormatError, analyze_zip, discover_stage_prefix


def decode_chunk_descriptors(data: bytes) -> list[dict[str, int]]:
    """Decode each 3-byte descriptor as in RSDKv4 Scene::LoadStageChunks."""
    if len(data) % 3:
        raise FormatError("128x128Tiles.bin length is not divisible by 3")
    result = []
    for offset in range(0, len(data), 3):
        packed, low_tile, collision = data[offset:offset + 3]
        result.append({
            "visual_plane": (packed >> 4) & 0x03,
            "direction": (packed >> 2) & 0x03,
            "tile_index": low_tile + ((packed & 0x03) << 8),
            "collision_path_a": (collision >> 4) & 0x0F,
            "collision_path_b": collision & 0x0F,
        })
    if len(result) % 64:
        raise FormatError("decoded descriptor count is not divisible into 8x8 chunks")
    return result


def analyze_chunks(input_zip: str, stage_hint: str = "ChaotixBonus") -> dict[str, Any]:
    act_report, _ = analyze_zip(input_zip, stage_hint)
    with zipfile.ZipFile(input_zip) as archive:
        prefix = discover_stage_prefix(archive, stage_hint)
        descriptors = decode_chunk_descriptors(archive.read(prefix + "128x128Tiles.bin"))

    chunk_count = len(descriptors) // 64
    referenced: set[int] = set()
    for act in act_report["acts"].values():
        referenced.update(int(key) for key in act["tile_ids"]["histogram"])

    chunks = {}
    for chunk_id in sorted(referenced):
        if chunk_id < 0 or chunk_id >= chunk_count:
            raise FormatError(f"Act map references missing chunk ID {chunk_id}; available 0..{chunk_count - 1}")
        entries = descriptors[chunk_id * 64:(chunk_id + 1) * 64]
        chunks[str(chunk_id)] = {
            "descriptor_count": len(entries),
            "visual_planes": dict(collections.Counter(str(x["visual_plane"]) for x in entries)),
            "directions": dict(collections.Counter(str(x["direction"]) for x in entries)),
            "collision_path_a": dict(collections.Counter(str(x["collision_path_a"]) for x in entries)),
            "collision_path_b": dict(collections.Counter(str(x["collision_path_b"]) for x in entries)),
            "tile_indices": [x["tile_index"] for x in entries],
        }

    return {
        "format": "RSDKv4-chunk-descriptor-analysis-v1",
        "source_archive": PurePosixPath(input_zip).name,
        "stage_directory": prefix,
        "descriptor_entry_bytes": 3,
        "descriptor_count": len(descriptors),
        "chunk_grid_size": "8x8 descriptors per 128x128 chunk",
        "available_chunk_count": chunk_count,
        "referenced_chunk_ids": sorted(referenced),
        "referenced_chunks": chunks,
        "conversion_note": "This is an intermediate RSDK descriptor map, not S3AIR tile/chunk data.",
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_zip")
    parser.add_argument("--stage-hint", default="ChaotixBonus")
    parser.add_argument("--out", default="chaotix_chunks.json")
    args = parser.parse_args()
    report = analyze_chunks(args.input_zip, args.stage_hint)
    with open(args.out, "w", encoding="utf-8") as stream:
        json.dump(report, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(f"Decoded {report['descriptor_count']} descriptors; referenced chunks: {report['referenced_chunk_ids']}")
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
