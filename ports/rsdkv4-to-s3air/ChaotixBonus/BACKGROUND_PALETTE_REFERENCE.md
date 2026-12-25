# Chaotix Bonus background palette reconstruction

This note records the palette animation used by the supplied `Background.txt` and the v0.10 preview's PNG variant strategy.

## Source frames and palette ranges

The supplied `Background.gif` is a single 512×1024 indexed sheet. `Background.txt` registers these frame rectangles:

| Source rectangle | Preview role | Palette treatment |
|---|---|---|
| (0,136)-(512,512) | Main vortex, 512×376 | Indexes 225–236, 12-step rotation |
| (0,512)-(256,768) | Center grain, 256×256 | Indexes 209–220, 12-step rotation |
| (1,1)-(9,9) | Particle 8×8 | Indexes 241–246, 6-step rotation |
| (10,1)-(16,7) | Particle 6×6 | Indexes 241–246, 6-step rotation |
| (17,1)-(21,5) | Particle 4×4 | Indexes 241–246, 6-step rotation |

Palette index 0 is transparent in the PNG export. The center 256×256 texture is fully opaque and intentionally visible through the transparent center of the vortex. Its blue lattice-like appearance is part of the supplied texture, not a generated Wall mesh.

## Rotation semantics

RSDKv4 `RotatePalette(palID, start, end, false)` shifts each palette entry left by one within the inclusive range: index `i` receives the previous value at `i+1`, and the old start value moves to the end.

The v0.10 preview uses a fixed update interval because it runs in a normal S3AIR level, not inside the source Bonus Stage simulation where `player.zvel` drives the timers:

- Main vortex: 225–236, one step every 20 preview frames (the preview's angle accumulator advances by 2 and the source animation timer trips at 40).
- Center grain: 209–220, one step every 16 frames.
- Particle highlights: 241–246, one step every 40 frames.

The local helper produces 42 RGBA PNGs (12 + 12 + 6×3). It does not bundle source media. The slow palette fade across 225–240 and dynamic direction changes from `player.zvel` are not implemented in this preview.

## Validation

The helper's unit tests cover the palette rotation direction, cycle wrap, frame sizes, alpha handling, audio copy, CLI path, and preview lifecycle. The source Lemon script still requires an in-game test on Android.