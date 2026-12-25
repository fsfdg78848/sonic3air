# Chaotix Bonus — RSDKv4 port status

**Current phase: parser + static mesh export + CPU-projected reference frame + source texture bridge. Not yet playable.**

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

## Engine triangle bridge added

The branch now contains `TEXTURED_MESH` and `VERTEX_COLOR_MESH` Geometry types, factory cleanup/pools, frame-collected queues in `VideoOut`, and rendering cases in both SoftwareRenderer and OpenGLRenderer. Both PNG-backed resource keys are registered by the separate resources-only mod ZIP; this is a texture registration package, not gameplay. Lemon can submit `Renderer.drawColorTriangle(..., renderQueue)` and `Renderer.drawTexturedTriangle(spriteKey, x/y positions, packed UV pairs, renderQueue)`. Each packed UV uses high 16 bits for U and low 16 bits for V; this keeps the native binding within Lemon's current 11-parameter registration overload limit. The shared queue preserves the order of interleaved textured and solid faces.

The queue is capped at 32,768 triangles per frame. Textured mesh submission accepts only PNG-backed `ComponentSprite` resources, not the source GIF palette sprite. The source GIF sheets are now converted to PNG and registered with S3AIR sprite definitions. This resolves the engine-side resource format requirement; actual textured geometry still needs in-game UV/alpha visual testing.

## Remaining Chaotix runtime work

1. ~~Convert `Display.gif` to PNG and register its sprite key.~~ Completed for `Display.gif` (512 × 512) and `Background.gif` (512 × 1024). The resources-only mod registers `chaotix_bonus_display` and `chaotix_bonus_background`; palette index 0 becomes transparent alpha without changing sheet dimensions or pixel coordinates.
2. Integrate the projector output with live camera pose and source active-column/layer/draw-distance culling, not the static reference camera.
3. Reimplement dynamic Blocks, Rings, Walls, Dust Cloud, HUD and background behavior.
4. Add player movement and RSDK-compatible collision response, ring pickup, springs, barriers, exit/finish and five-Act selection.
5. Intercept checkpoints only at `rings >= 150`; preserve and restore the source stage, checkpoint, player and progression state on all return/death/quit paths.
6. Compile and test both rendering backends, then build and install the actual S3AIR Mod.

GitHub Actions run #204 completed successfully: source-layout check passed, Android Debug APK compilation succeeded, APK runtime asset verification passed, and ARM64 native libraries were verified. The APK was 95,171,871 bytes; artifact ID `17865589847` is available at https://github.com/fsfdg78848/sonic3air/actions/runs/51829931627/artifacts/17865589847. No in-game visual smoke test has yet been performed.

This directory does **not** contain an installable S3AIR Mod ZIP or playable stage.
