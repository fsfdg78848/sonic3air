#!/usr/bin/env python3
"""Project Chaotix Bonus static faces using RSDKv4 scene transform rules.

Produces a CPU-projected, painter-sorted 2D polygon list for renderer work.
It does not run dynamic visibility filtering, object updates, collision,
player movement, texture sampling, or the full camera state machine.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

from export_chaotix_mesh import export_meshes, get_stage_dimensions, trunc_div
from parse_rsdkv4_act import analyze_zip

BLOCK_TOP_COLORS = [0xFFE0E000, 0xFFE0E0E0, 0xFF8080E0, 0xFFE0E000] + [0xFFE0E0E0] * 10 + [0xFFE0E000] * 4
BLOCK_SIDE_COLORS = [0xFFE08000, 0xFF808080, 0xFF6060C0, 0xFFE08000] + [0xFF808080] * 10 + [0xFFE08000] * 4
BLOCK_BOTTOM_COLORS = [0xFFA06040, 0xFF002020, 0xFF202080, 0xFFA06040] + [0xFF002020] * 10 + [0xFFA06040] * 4
BLOCK_SPRITE_X = [2, 2, 37, 72, 107, 142, 177, 212, 247, 282, 317, 352, 2, 37, 37, 72, 107, 142]
BLOCK_SPRITE_Y = [2, 103, 103, 103, 103, 103, 103, 103, 103, 103, 103, 103, 173, 173, 2, 2, 2, 2]
WALL_SPRITE_X = [2, 387, 387, 387, 387, 387, 387]
WALL_SPRITE_Y = [138, 138, 103, 138, 103, 138, 103]
WALL_SPRITE_W = [32, 32, 32, 32, 63, 32, 96]
WALL_SPRITE_H = [32, 32, 32, 64, 32, 96, 32]
RING_SPRITE_X = [2, 21, 39, 58, 77, 96, 115, 134, 173, 192, 211, 230]
RING_SPRITE_Y = 39
CHAOTIX_DISPLAY_SHEET = "Data/Sprites/Chaotix/Display.gif"
CHAOTIX_DISPLAY_SIZE = [512, 512]


def source_wrap_delta(position: int, world_position: int, dimension: int) -> int:
    """Return the offset added by the source Block_WrapObject routine."""
    world = position + world_position
    half = trunc_div(dimension, 2)
    if world >= half:
        amount = abs(world) + half
        return -trunc_div(amount, dimension) * dimension
    if world < half - dimension:
        amount = abs(world) - (half - dimension)
        return trunc_div(amount, dimension) * dimension
    return 0


def wrap_mesh(mesh: dict[str, Any], world_x: int, world_y: int, stage_width: int, stage_height: int) -> list[list[int]]:
    vertices = [vertex[:] for vertex in mesh["vertices"]]
    if not vertices:
        return vertices
    dx = source_wrap_delta(vertices[0][0], world_x, stage_width)
    dy = source_wrap_delta(vertices[0][1], world_y, stage_height)
    for vertex in vertices:
        vertex[0] += dx
        vertex[1] += dy
    return vertices


def uv_rect(x: int, y: int, width: int, height: int) -> list[list[int]]:
    # RSDK face order: A bottom-left, B bottom-right, C top-right, D top-left.
    return [[x, y + height], [x + width, y + height], [x + width, y], [x, y]]


def block_uv(prop: int, frame: int) -> list[list[int]]:
    if prop == 4:
        x, y = 107, [103, 138, 173, 138][frame % 4]
    elif prop == 5:
        x, y = 142, [103, 138, 173, 138][frame % 4]
    elif 6 <= prop <= 11:
        x_values = {6: 177, 7: 212, 8: 247, 9: 282, 10: 317, 11: 352}
        x, y = x_values[prop], [103, 138, 173][frame % 3]
    else:
        x, y = BLOCK_SPRITE_X[prop], BLOCK_SPRITE_Y[prop]
    return uv_rect(x, y, 32, 32)


def visible_block_faces(screen_side_x: int) -> list[int]:
    """Mirror Block_HideFaces: strict greater-than 44 / less-than -44."""
    faces = [0, 1, 2, 3, 4, 5]
    if screen_side_x > 44:
        faces.remove(4)
    elif screen_side_x < -44:
        faces.remove(5)
    else:
        faces.remove(4)
        faces.remove(5)
    return faces


def face_material(mesh: dict[str, Any], face_index: int, frame: int) -> dict[str, Any]:
    prop = mesh["property"]
    if mesh["type"] == "Block":
        if face_index == 0:
            return {"kind": "textured", "uv": block_uv(prop, frame), "source_sheet": "chaotix_display"}
        color = 0
        if face_index == 2:
            color = BLOCK_BOTTOM_COLORS[prop]
        elif face_index == 3:
            color = BLOCK_TOP_COLORS[prop]
        elif face_index in (4, 5):
            color = BLOCK_SIDE_COLORS[prop]
        return {"kind": "solid_color", "rgba32_source": color}

    if mesh["type"] == "Wall":
        return {
            "kind": "textured",
            "uv": uv_rect(WALL_SPRITE_X[prop], WALL_SPRITE_Y[prop], WALL_SPRITE_W[prop], WALL_SPRITE_H[prop]),
            "source_sheet": "chaotix_display",
        }

    if mesh["type"] == "Ring":
        if frame > 11:
            return {"kind": "solid_color", "rgba32_source": 0}
        ring_frame = max(0, frame)
        return {
            "kind": "textured",
            "uv": uv_rect(RING_SPRITE_X[ring_frame], RING_SPRITE_Y, 16, 16),
            "source_sheet": "chaotix_display",
        }
    return {"kind": "unknown"}


def project_vertex(vertex: list[int], world_x: int, world_y: int, world_z: int,
                   projection_x: int, projection_y: int, center_x: int, center_y: int) -> dict[str, int] | None:
    tx = vertex[0] + world_x
    ty = vertex[1] + world_y
    tz = vertex[2] + world_z
    if tz <= 0:
        return None
    return {
        "x": center_x + trunc_div(projection_x * tx, tz),
        "y": center_y - trunc_div(projection_y * ty, tz),
        "depth": tz,
    }


def project_act(input_zip: str, act_id: str, world_x: int = 2304, world_y: int = -2304,
                world_z: int = 8000, projection_x: int = 200, projection_y: int = 200,
                screen_width: int = 320, screen_height: int = 240) -> dict[str, Any]:
    _, meshes_by_act = export_meshes(input_zip)
    _, acts = analyze_zip(input_zip)
    if act_id not in meshes_by_act:
        raise ValueError(f"Unknown Act {act_id}; available Acts: {', '.join(meshes_by_act)}")

    parsed = acts[act_id]
    stage_width, stage_height, stage_property = get_stage_dimensions(parsed["objects"])
    object_by_index = {obj["index"]: obj for obj in parsed["objects"]}
    draw_faces: list[dict[str, Any]] = []
    skipped_near_plane = 0
    hidden_side_faces = 0

    for mesh in meshes_by_act[act_id]:
        source_obj = object_by_index[mesh["source_object_index"]]
        frame = source_obj.get("optional", {}).get("frame", 0)
        vertices = wrap_mesh(mesh, world_x, world_y, stage_width, stage_height)
        projected_vertices = [
            project_vertex(v, world_x, world_y, world_z, projection_x, projection_y,
                           screen_width // 2, screen_height // 2)
            for v in vertices
        ]

        visible_face_indices = list(range(len(mesh["faces"])))
        if mesh["type"] == "Block":
            # Source reads vertexBuffer[face.a].x + stage.worldxPos + 48.
            screen_side_x = vertices[0][0] + world_x + 48
            visible_face_indices = visible_block_faces(screen_side_x)
            hidden_side_faces += 6 - len(visible_face_indices)

        for face_index in visible_face_indices:
            face = mesh["faces"][face_index]
            face_vertices = [projected_vertices[index] for index in face["vertices"]]
            if any(vertex is None for vertex in face_vertices):
                skipped_near_plane += 1
                continue
            depth = trunc_div(sum(vertex["depth"] for vertex in face_vertices), len(face_vertices))
            draw_faces.append({
                "source_object_index": mesh["source_object_index"],
                "object_type": mesh["type"],
                "face_index": face_index,
                "depth": depth,
                "points": [{"x": v["x"], "y": v["y"]} for v in face_vertices],
                "triangles": [[0, 1, 2], [0, 2, 3]],
                "material": face_material(mesh, face_index, frame),
            })

    # Scene3D::Sort3DDrawList orders mean transformed Z descending.
    draw_faces.sort(key=lambda face: face["depth"], reverse=True)
    return {
        "format": "ChaotixBonus-projected-frame-v1",
        "act": int(act_id),
        "source_archive": Path(input_zip).name,
        "stage_dimensions": {
            "width": stage_width, "height": stage_height, "controller_property": stage_property
        },
        "texture_source": {
            "script_sheet": "chaotix_display",
            "archive_path": CHAOTIX_DISPLAY_SHEET,
            "image_size": CHAOTIX_DISPLAY_SIZE,
            "loaded_by": "BonusStage.ObjectStartup",
            "used_by": "Draw3DScene() resolves scriptInfo->spriteSheetID",
        },
        "camera": {
            "world_translation": {"x": world_x, "y": world_y, "z": world_z},
            "projection": {"x": projection_x, "y": projection_y},
            "screen": {
                "width": screen_width, "height": screen_height,
                "center_x": screen_width // 2, "center_y": screen_height // 2,
            },
        },
        "face_count": len(draw_faces),
        "skipped_near_plane_faces": skipped_near_plane,
        "hidden_side_faces": hidden_side_faces,
        "depth_sort": "average transformed Z, descending (far-to-near), stable for equal depths",
        "faces": draw_faces,
        "limitations": [
            "Reference camera pose only; the source script changes world translation during play.",
            "Source active-column/layer and draw-distance filtering is not applied; all parsed objects are included.",
            "Object frames are sampled from their initial Act record; animation/state progression is not simulated.",
            "This is a projected polygon intermediate, not a native S3AIR Mod or playable scene.",
        ],
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_zip")
    parser.add_argument("--act", required=True, choices=["1", "2", "3", "4", "5"])
    parser.add_argument("--world-x", type=int, default=2304)
    parser.add_argument("--world-y", type=int, default=-2304)
    parser.add_argument("--world-z", type=int, default=8000)
    parser.add_argument("--projection-x", type=int, default=200)
    parser.add_argument("--projection-y", type=int, default=200)
    parser.add_argument("--width", type=int, default=320)
    parser.add_argument("--height", type=int, default=240)
    parser.add_argument("--out", default="chaotix_projected_frame.json")
    args = parser.parse_args()
    report = project_act(args.input_zip, args.act, args.world_x, args.world_y, args.world_z,
                         args.projection_x, args.projection_y, args.width, args.height)
    Path(args.out).write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Act {args.act}: {report['face_count']} projected faces; "
          f"{report['skipped_near_plane_faces']} behind near plane; {report['hidden_side_faces']} hidden side faces")
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
