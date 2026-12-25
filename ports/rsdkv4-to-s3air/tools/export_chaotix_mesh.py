#!/usr/bin/env python3
"""Export static Chaotix Bonus Block, Wall and Ring meshes from RSDKv4 Act data.

The export follows the source script's 3D vertex construction and face order.
It does not emulate updates, collision, visibility, texture UVs or projection.
"""
from __future__ import annotations

import argparse
import json
from collections import Counter
from pathlib import Path
from typing import Any

from parse_rsdkv4_act import analyze_zip

STAGE_WIDTH = 2304
STAGE_HEIGHT = 2304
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
    return (abs(value) // divisor) * (-1 if value < 0 else 1)


def c_mod(value: int, divisor: int) -> int:
    return value - trunc_div(value, divisor) * divisor


def source_world_base(obj: dict[str, Any], z_offset_scale: int) -> tuple[int, int, int]:
    x_pixel = obj["x_fixed_16_16"] >> 16
    y_flipped_pixel = (-obj["y_fixed_16_16"]) >> 16
    x = x_pixel * 3
    y_scaled = y_flipped_pixel * 3
    y = c_mod(y_scaled, STAGE_HEIGHT)
    layer = abs(trunc_div(y_scaled, STAGE_HEIGHT))
    z = layer * LAYER_SPACING * 96 + obj.get("optional", {}).get("value3", 0) * z_offset_scale
    return x, y, z


def build_mesh(obj: dict[str, Any]) -> dict[str, Any] | None:
    type_name = obj["type_name"]
    prop = obj["property"]
    if type_name == "Block":
        base = source_world_base(obj, 24)
        base_vertices = [[base[i] + offset[i] for i in range(3)] for offset in BLOCK_OFFSETS]
        vertices = []
        faces = []
        for face in BLOCK_FACES:
            first_vertex = len(vertices)
            vertices.extend([base_vertices[index][:] for index in face["vertices"]])
            faces.append({
                "vertices": [first_vertex, first_vertex + 1, first_vertex + 2, first_vertex + 3],
                "material_role": face["material_role"],
            })
        return {
            "source_object_index": obj["index"], "type": "Block",
            "block_kind": BLOCK_TYPES.get(prop, f"unknown_{prop}"),
            "property": prop, "vertices": vertices, "faces": faces,
            "source_optional": obj["optional"],
        }

    if type_name == "Wall":
        base = source_world_base(obj, 4)
        offsets = [list(value) for value in BLOCK_OFFSETS[:4]]
        if prop == 3:
            for value in offsets: value[1] *= 2
        elif prop == 4:
            for value in offsets: value[0] *= 2
        elif prop == 5:
            for value in offsets: value[1] *= 3
        elif prop == 6:
            for value in offsets: value[0] *= 3
        vertices = [[base[i] + offset[i] for i in range(3)] for offset in offsets]
        return {
            "source_object_index": obj["index"], "type": "Wall",
            "property": prop, "vertices": vertices,
            "faces": [{"vertices": [0, 1, 2, 3], "material_role": "textured_wall"}],
            "source_optional": obj["optional"],
        }

    if type_name == "Ring":
        base = source_world_base(obj, 4)
        vertices = [[base[i] + offset[i] for i in range(3)] for offset in RING_OFFSETS]
        return {
            "source_object_index": obj["index"], "type": "Ring",
            "property": prop, "vertices": vertices,
            "faces": [{"vertices": [0, 1, 2, 3], "material_role": "textured_ring"}],
            "source_optional": obj["optional"],
        }
    return None


def export_meshes(input_zip: str, stage_hint: str = "ChaotixBonus") -> tuple[dict[str, Any], dict[str, list[dict[str, Any]]]]:
    _, acts = analyze_zip(input_zip, stage_hint)
    report: dict[str, Any] = {
        "format": "ChaotixBonus-static-mesh-export-v1",
        "source_archive": Path(input_zip).name,
        "coordinate_space": "RSDKv4 source world coordinates before camera wrapping/projection",
        "constants": {
            "stage_width": STAGE_WIDTH, "stage_height": STAGE_HEIGHT,
            "layer_spacing": LAYER_SPACING, "xy_scale": 3,
            "block_vertex_half_extent": 48, "ring_vertex_half_extent": 24,
        },
        "acts": {},
        "limitations": [
            "Static geometry only; dynamic object update logic is not executed.",
            "Texture UVs, exact face colors, camera projection, depth sorting and face culling are not exported.",
            "RSDK collision and player movement are not converted.",
            "The generated JSON is not an S3AIR mesh or Mod package.",
        ],
    }
    meshes_by_act: dict[str, list[dict[str, Any]]] = {}
    for act_id, parsed in acts.items():
        meshes = [mesh for obj in parsed["objects"] if (mesh := build_mesh(obj)) is not None]
        meshes_by_act[act_id] = meshes
        type_counts = Counter(mesh["type"] for mesh in meshes)
        all_vertices = [vertex for mesh in meshes for vertex in mesh["vertices"]]
        bounds = {}
        if all_vertices:
            for axis, index in (("x", 0), ("y", 1), ("z", 2)):
                bounds[axis] = {
                    "min": min(vertex[index] for vertex in all_vertices),
                    "max": max(vertex[index] for vertex in all_vertices),
                }
        report["acts"][act_id] = {
            "mesh_count": len(meshes),
            "vertex_count": len(all_vertices),
            "face_count": sum(len(mesh["faces"]) for mesh in meshes),
            "object_type_counts": dict(type_counts),
            "block_property_counts": dict(Counter(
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
