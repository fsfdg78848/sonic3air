#!/usr/bin/env python3
"""Convert an indexed RSDKv4 GIF sheet to RGBA PNG, preserving palette-index transparency.

RSDKv4 sprite sheets use palette index 0 as transparent even when the GIF
header does not declare a transparency extension. This converter preserves
all other palette indices as opaque, including pixels sharing the same RGB
value as index 0.
"""
from __future__ import annotations
import argparse
from pathlib import Path
from typing import Optional
from PIL import Image

def convert_frame(source: Image.Image, frame_index: Optional[int] = None, transparent_index: int = 0) -> Image.Image:
    frame_count = int(getattr(source, "n_frames", 1))
    if frame_index is None:
        if frame_count != 1:
            raise ValueError("Animated GIF detected; pass --frame explicitly to choose a frame")
        frame_index = 0
    if frame_index < 0 or frame_index >= frame_count:
        raise ValueError(f"Frame {frame_index} is out of range (0..{frame_count - 1})")
    source.seek(frame_index)
    if source.mode != "P":
        raise ValueError(f"Expected an indexed palette image (mode P), got {source.mode}")
    declared_transparency = source.info.get("transparency")
    if declared_transparency is not None and int(declared_transparency) != transparent_index:
        raise ValueError(f"GIF declares transparent index {declared_transparency}, but conversion requested index {transparent_index}")
    indexed = source.copy()
    rgba = indexed.convert("RGBA")
    alpha = Image.new("L", indexed.size)
    alpha.putdata([0 if int(pixel) == transparent_index else 255 for pixel in indexed.getdata()])
    rgba.putalpha(alpha)
    return rgba

def convert_file(input_path: Path, output_path: Path, frame_index: Optional[int] = None, transparent_index: int = 0) -> tuple[int, int]:
    if not input_path.is_file():
        raise FileNotFoundError(input_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(input_path) as source:
        output = convert_frame(source, frame_index, transparent_index)
        dimensions = output.size
        output.save(output_path, format="PNG", optimize=True)
    with Image.open(output_path) as check:
        if check.format != "PNG" or check.mode != "RGBA" or check.size != dimensions:
            raise RuntimeError("PNG verification failed: format, mode, or dimensions changed")
    return dimensions

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--frame", type=int, default=None)
    parser.add_argument("--transparent-index", type=int, default=0)
    args = parser.parse_args()
    if not 0 <= args.transparent_index <= 255:
        parser.error("--transparent-index must be between 0 and 255")
    try:
        width, height = convert_file(args.input, args.output, args.frame, args.transparent_index)
    except (OSError, ValueError, RuntimeError) as exc:
        parser.error(str(exc))
    print(f"Converted {args.input} -> {args.output} ({width}x{height}, transparent palette index {args.transparent_index})")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
