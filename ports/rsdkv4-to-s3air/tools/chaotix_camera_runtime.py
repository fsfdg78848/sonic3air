#!/usr/bin/env python3
"""Reference model for the RSDKv4 Chaotix Bonus camera and visibility culler."""
from __future__ import annotations
from dataclasses import dataclass
from typing import Any, Iterable

FIXED_SHIFT = 16
CAMERA_SHIFT = 7
DEFAULT_COLUMNS = 2
DEFAULT_LAYER_SPACING = 6
DEFAULT_DRAW_DISTANCE = 6
DEFAULT_PLAYER_Z_OFFSET = 380


def trunc_div(numerator: int, denominator: int) -> int:
    """Integer division truncated toward zero, matching the source script."""
    if denominator == 0:
        raise ZeroDivisionError("integer division by zero")
    quotient = abs(numerator) // abs(denominator)
    return -quotient if (numerator < 0) != (denominator < 0) else quotient


@dataclass
class CameraState:
    world_x: int = 2304
    world_y: int = -2304
    world_z: int = 8000
    current_column: int = 0
    current_layer: int = 0
    drawn_layer: int = 0
    player_z_offset: int = DEFAULT_PLAYER_Z_OFFSET
    columns: int = DEFAULT_COLUMNS
    layer_spacing: int = DEFAULT_LAYER_SPACING
    draw_distance: int = DEFAULT_DRAW_DISTANCE
    stage_height: int = 2304

    def copy(self) -> "CameraState":
        return CameraState(**self.__dict__)


def layer_from_world_z(world_z: int, player_z_offset: int = DEFAULT_PLAYER_Z_OFFSET,
                       layer_spacing: int = DEFAULT_LAYER_SPACING) -> int:
    """Mirror FlipSign(worldzPos - player.zOffset) / (layerSpacing * 96)."""
    return trunc_div(-(world_z - player_z_offset), layer_spacing * 96)


def advance_camera(state: CameraState, x_velocity: int = 0,
                   y_velocity: int = 0, z_velocity: int = 0
                   ) -> tuple[CameraState, bool, bool]:
    """Advance one frame; return (state, blocks_dirty, column_wrapped).

    The original column-wrap branch resets current/drawn layer and world Z but
    leaves its stage.updateBlocks assignment commented out. This model retains
    that source behavior; column_wrapped is returned separately for callers.
    """
    if state.stage_height not in (1536, 2304):
        raise ValueError("stage_height must be 1536 or 2304")
    result = state.copy()
    result.world_x += x_velocity >> CAMERA_SHIFT
    result.world_y += y_velocity >> CAMERA_SHIFT
    result.world_z += z_velocity >> CAMERA_SHIFT

    column_wrapped = False
    if result.world_z < 0:
        chunk_count = trunc_div(trunc_div(result.stage_height, 128), 3)
        threshold = 255 - chunk_count
        if chunk_count * result.current_layer > threshold:
            result.current_column += 1
            if result.current_column >= result.columns:
                result.current_column = 0
            result.current_layer = 0
            result.drawn_layer = 0
            result.world_z = 5000
            column_wrapped = True
        else:
            result.current_layer = layer_from_world_z(
                result.world_z, result.player_z_offset, result.layer_spacing
            )
    else:
        result.current_layer = layer_from_world_z(
            result.world_z, result.player_z_offset, result.layer_spacing
        )

    blocks_dirty = abs(result.drawn_layer - result.current_layer) >= 1
    if blocks_dirty:
        result.drawn_layer = result.current_layer
    return result, blocks_dirty, column_wrapped


def is_object_visible(x_fixed_16_16: int, y_fixed_16_16: int,
                      stage_width: int, stage_height: int,
                      current_column: int = 0, drawn_layer: int = 0,
                      draw_distance: int = DEFAULT_DRAW_DISTANCE) -> bool:
    """Mirror the source Block/Wall/Ring active-column and layer-window tests."""
    if stage_width <= 0 or stage_height <= 0 or draw_distance < 0:
        raise ValueError("stage dimensions must be positive and draw_distance non-negative")
    if current_column not in range(DEFAULT_COLUMNS):
        raise ValueError("current_column must be 0 or 1")

    x = x_fixed_16_16 >> FIXED_SHIFT
    y = y_fixed_16_16 >> FIXED_SHIFT
    left = trunc_div(current_column * stage_width, 3)
    right = trunc_div((current_column + 1) * stage_width, 3)
    in_column = x >= left and x < right

    layer_center_y = trunc_div((drawn_layer + 4) * stage_height, 3)
    normalized_distance = trunc_div(abs(y - layer_center_y) * 3, stage_height)
    return in_column and normalized_distance < draw_distance


def visibility_summary(objects: Iterable[dict[str, Any]], stage_width: int,
                       stage_height: int, current_column: int = 0,
                       drawn_layer: int = 0, draw_distance: int = DEFAULT_DRAW_DISTANCE
                       ) -> dict[str, Any]:
    """Count visible Block/Wall/Ring records for a source camera pose."""
    totals: dict[str, int] = {}
    visible: dict[str, int] = {}
    for obj in objects:
        kind = str(obj.get("type_name", "Unknown"))
        if kind not in {"Block", "Wall", "Ring"}:
            continue
        totals[kind] = totals.get(kind, 0) + 1
        if is_object_visible(
            int(obj["x_fixed_16_16"]), int(obj["y_fixed_16_16"]),
            stage_width, stage_height, current_column, drawn_layer, draw_distance
        ):
            visible[kind] = visible.get(kind, 0) + 1
    for kind in totals:
        visible.setdefault(kind, 0)
    total_count = sum(totals.values())
    visible_count = sum(visible.values())
    return {
        "total_cullable_objects": total_count,
        "visible_cullable_objects": visible_count,
        "inactive_cullable_objects": total_count - visible_count,
        "by_type": {
            kind: {"total": totals[kind], "visible": visible[kind],
                   "inactive": totals[kind] - visible[kind]}
            for kind in sorted(totals)
        },
    }
