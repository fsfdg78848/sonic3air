#!/usr/bin/env python3
"""Export static Chaotix Bonus Block, Wall and Ring meshes from RSDKv4 Act data."""
from __future__ import annotations

import argparse
import collections
import json
import zipfile
from pathlib import PurePosixPath
from typing import Any

from parse_rsdkv4_act import analyze_zip

DEFAULT_STAGE_WIDTH = 2304
DEFAULT_STAGE_HEIGHT = 2304
LAYER_SPACING = 6
BLOCK_OFFSETS = [
    (-48, -48, -48), (48, -48, -48), (48, 48, -48), (-48, 48, -48),
    (-48, -48, 48), (48, -48, 48), (48, 48, 48), (-48, 48, 48),
]
RING_OFFSETS = [(-24, -24, 0), (24, -24, 0), (24, 24, 0), (-24, 24, 0)]
BLOCK_FACES = [
    {"vertices": [0, 1, 2, 3], "material_role": "textured_front"},
    {"vertices": [4, 5, 6, 7], "material_role": "colored_back"},
    {"vertices": [0, 4, 5, 1], "material_role": "colored_bottom"},
    {"vertices": [3, 2, 6, 7], "material_role": "colored_top"},
    {"vertices": [1, 5, 6, 2], "material_role": "colored_right"},
    {"vertices": [0, 3, 7, 4], "material_role": "colored_left"},
]
BLOCK_TYPES = {
    0: "rings", 1: "solid", 2: "breakable", 3: "points", 4: "damage",
    5: "exit", 6: "y_spring_1", 7: "y_spring_2", 8: "y_spring_3",
    9: "r_spring_1", 10: "r_spring_2", 11: "r_spring_3", 12: "up",
    13: "down", 14: "barrier", 15: "thunder_barrier", 16: "flame_barrier",
    17: "aqua_barrier",
}


def trunc_div(value: int, divisor: int) -> int:
    return abs(value) // divisor * (-1 if value < 0 else 1)


def c_mod(value: int, divisor: int) -> int:
    return value - trunc_div(value, divisor) * divisor


def get_stage_dimensions(objects: list[dict[str, Any]]) -> tuple[int, int, int]:
    """Read act-specific width and height from the Bonus Stage controller."""
    stages = [obj for obj in objects if obj["type_name"] == "Bonus Stage"]
    if len(stages) != 1:
        raise ValueError(f"expected exactly one Bonus Stage controller, found {len(stages)}")
    prop = stages[0]["property"]
    dimension = 2304 if prop == 1 else 1536
    return dimension, dimension, prop


def source_world_base(obj: dict[str, Any], z_offset_scale: int,
                      stage_height: int = DEFAULT_STAGE_HEIGHT) -> tuple[int, int, int]:
    x_pixel = obj["x_fixed_16_16"] >> 16
    y_flipped_pixel = (-obj["y_fixed_16_16"]) >> 16
    x = x_pixel * 3
    y_scaled = y_flipped_pixel * 3
    y = c_mod(y_scaled, stage_height)
    layer = abs(trunc_div(y_scaled, stage_height))
    z = layer * LAYER_SPACING * 96 + obj.get("optional", {}).get("value3", 0) * z_offset_scale
    return x, y, z


def build_mesh(obj: dict[str, Any], stage_height: int = DEFAULT_STAGE_HEIGHT) -> dict[str, Any] | None:
    name = obj["type_name"]
    prop = obj["property"]
    if name == "Block":
        base = source_world_base(obj, 24, stage_height)
        base_vertices = [[base[i] + offset[i] for i in range(3)] for offset in BLOCK_OFFSETS]
        vertices = []
        faces = []
        for face in BLOCK_FACES:
            start = len(vertices)
            vertices.extend([base_vertices[index][:] for index in face["vertices"]])
            faces.append({
                "vertices": [start, start + 1, start + 2, start + 3],
                "material_role": face["material_role"],
            })
        return {
            "source_object_index": obj["index"], "type": "Block",
            "block_kind": BLOCK_TYPES.get(prop, f"unknown_{prop}"),
            "property": prop, "vertices": vertices, "faces": faces,
            "source_optional": obj["optional"],
        }

    if name == "Wall":
        base = source_world_base(obj, 4, stage_height)
        offsets = [list(v) for v in BLOCK_OFFSETS[:4]]
        if prop == 3:
            for v in offsets: v[1] *= 2
        elif prop == 4:
            for v in offsets: v[0] *= 2
        elif prop == 5:
            for v in offsets: v[1] *= 3
        elif prop == 6:
            for v in offsets: v[0] *= 3
        vertices = [[base[i] + offset[i] for i in range(3)] for offset in offsets]
        return {
            "source_object_index": obj["index"], "type": "Wall", "property": prop,
            "vertices": vertices,
            "faces": [{"vertices": [0, 1, 2, 3], "material_role": "textured_wall"}],
            "source_optional": obj["optional"],
        }

    if name == "Ring":
        base = source_world_base(obj, 4, stage_height)
        vertices = [[base[i] + offset[i] for i in range(3)] for offset in RING_OFFSETS]
        return {
            "source_object_index": obj["index"], "type": "Ring", "property": prop,
            "vertices": vertices,
            "faces": [{"vertices": [0, 1, 2, 3], "material_role": "textured_ring"}],
            "source_optional": obj["optional"],
        }
    return None


def export_meshes(input_zip: str, stage_hint: str = "ChaotixBonus") -> tuple[dict[str, Any], dict[str, list[dict[str, Any]]]]:
    _, acts = analyze_zip(input_zip, stage_hint)
    report: dict[str, Any] = {
        "format": "ChaotixBonus-static-mesh-export-v2",
        "source_archive": PurePosixPath(input_zip).name,
        "coordinate_space": "RSDKv4 source world coordinates before camera wrapping/projection",
        "constants": {
            "stage_width_by_property": {"1": 2304, "0": 1536},
            "layer_spacing": LAYER_SPACING, "xy_scale": 3,
            "block_vertex_half_extent": 48, "ring_vertex_half_extent": 24,
        },
        "acts": {},
        "limitations": [
            "Static mesh extraction only; dynamic object update logic is not executed.",
            "Texture UVs/colors, camera projection, depth sorting and face hiding are not included by this exporter.",
            "RSDK collision and player movement are not converted.",
            "The JSON is not an S3AIR mesh or Mod package.",
        ],
    }
    meshes_by_act: dict[str, list[dict[str, Any]]] = {}
    for act_id, parsed in acts.items():
        width, height, prop = get_stage_dimensions(parsed["objects"])
        meshes = [mesh for obj in parsed["objects"] if (mesh := build_mesh(obj, height)) is not None]
        meshes_by_act[act_id] = meshes
        counts = collections.Counter(mesh["type"] for mesh in meshes)
        verts = [v for mesh in meshes for v in mesh["vertices"]]
        bounds = {
            axis: {"min": min(v[i] for v in verts), "max": max(v[i] for v in verts)}
            for i, axis in enumerate(("x", "y", "z"))
        } if verts else {}
        report["acts"][act_id] = {
            "stage_dimensions": {"width": width, "height": height, "controller_property": prop},
            "mesh_count": len(meshes), "vertex_count": len(verts),
            "face_count": sum(len(mesh["faces"]) for mesh in meshes),
            "object_type_counts": dict(counts),
            "block_property_counts": dict(collections.Counter(
                str(mesh["property"]) for mesh in meshes if mesh["type"] == "Block"
            )),
            "world_bounds": bounds,
        }
    return report, meshes_by_act


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_zip")
    parser.add_argument("--stage-hint", default="ChaotixBonus")
    parser.add_argument("--out", default="chaotix_mesh_summary.json")
    parser.add_argument("--export-meshes", help="optional directory for per-Act static mesh JSON")
    args = parser.parse_args()
    report, meshes = export_meshes(args.input_zip, args.stage_hint)
    Path(args.out).write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if args.export_meshes:
        target = Path(args.export_meshes)
        target.mkdir(parents=True, exist_ok=True)
        for act_id, stage_meshes in meshes.items():
            (target / f"Act{act_id}_meshes.json").write_text(
                json.dumps({"act": int(act_id), "meshes": stage_meshes}, ensure_ascii=False, indent=2) + "\n",
                encoding="utf-8",
            )
    for act_id, item in report["acts"].items():
        print(f"Act {act_id}: {item['mesh_count']} meshes, {item['vertex_count']} vertices, {item['face_count']} faces")
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
