# Chaotix Bonus — RSDKv4 port status

**Current phase: source parser + static mesh export + CPU-projected reference frame. Not yet playable.**

## Per-Act data verified

| Act | World size | Objects | Mesh objects | Static faces |
|---|---:|---:|---:|---:|
| 1 | 2304 × 2304 | 1,017 | 1,014 | 4,169 |
| 2 | 1536 × 1536 | 1,009 | 1,006 | 4,121 |
| 3 | 2304 × 2304 | 1,021 | 1,018 | 2,408 |
| 4 | 1536 × 1536 | 423 | 420 | 1,650 |
| 5 | 2304 × 2304 | 699 | 696 | 1,601 |

All five Act files parse exactly to EOF. The 128x128Tiles file has 512 8 × 8 descriptor chunks; the maps reference IDs 0 and 386–393. StageConfig object IDs 1–7 map to Bonus Stage, Dust Cloud, Block, Ring, Wall, HUD and Background.

## CPU 3D frame reconstruction

The RSDKv4 engine uses CPU-side fixed-point transforms and painter sorting here; `Draw3DScene()` transforms the scene, sorts quads by mean transformed Z descending, then perspective-projects them. This mod calls it after setting world translation to (2304, -2304, 8000) and projection to (200, 200). The texture sheet is `Data/Sprites/Chaotix/Display.gif` (512 × 512); the source interpreter passes `scriptInfo->spriteSheetID` to `Draw3DScene()`.

The new projector implements source coordinate wrapping, perspective projection, block side hiding, textured UV rectangles, solid face colors, and average-Z ordering. With the initial reference pose it produces:

| Act | Projected faces | Hidden side faces | Behind near plane |
|---|---:|---:|---:|
| 1 | 3,511 | 658 | 0 |
| 2 | 3,479 | 642 | 0 |
| 3 | 2,127 | 281 | 0 |
| 4 | 1,381 | 269 | 0 |
| 5 | 1,419 | 182 | 0 |
| **Total** | **11,917** | **2,032** | **0** |

The reference output summary is `ChaotixBonus/projected_frame_summary.json`. It is one static starting pose and includes all parsed objects; it does not apply the source active-column/layer visibility window.

## Correct entry condition

The supplied BonusEntry script currently contains a 30-ring threshold. The requested port must use **150 or more rings at a checkpoint**. The five Bonus Acts must be reachable and return to the originating S3AIR stage while restoring player/checkpoint state. The source's temporary RAM backup is not copied as-is; a dedicated validated state container is required.

## Next engine work

S3AIR has triangle drawing support at the lower Drawer layer, but its in-game Geometry pipeline needs a mesh geometry type. Next: add an in-game representation for projected 2D triangles with either UV+texture or per-vertex color; implement it in both software and OpenGL renderer paths; expose safe enqueue/texture APIs to Lemon. Then add dynamic camera updates, source visibility filtering, animations, and gameplay/collision logic.

This directory does **not** contain an installable S3AIR Mod ZIP or playable stage.
