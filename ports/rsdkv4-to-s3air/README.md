# S3AIR RSDKv4 Chaotix Bonus conversion tools — v0.5

This package contains source-analysis and intermediate geometry conversion tools for the five Chaotix Bonus RSDKv4 Acts. It excludes original art, audio, stage binaries, and encrypted Data.rsdk packs. It is **not** an installable or playable S3AIR Mod.

## Tools

- `tools/parse_rsdkv4_act.py`: reads StageConfig and Act1–Act5 chunk maps/object records.
- `tools/parse_rsdkv4_chunks.py`: decodes the three-byte 128x128 chunk descriptors.
- `tools/export_chaotix_mesh.py`: exports static Block, Wall and Ring geometry using correct per-Act 1536/2304 world-wrap dimensions.
- `tools/project_chaotix_frame.py`: applies RSDKv4 wrapping, reference-camera translation, perspective projection, Block_HideFaces, UV/color materials, and far-to-near average-depth sorting.

## Run

```sh
python tools/parse_rsdkv4_act.py /path/to/port.zip --out chaotix-analysis.json --export-acts chaotix-acts
python tools/parse_rsdkv4_chunks.py /path/to/port.zip --out chaotix-chunks.json
python tools/export_chaotix_mesh.py /path/to/port.zip --out chaotix-mesh-summary.json --export-meshes chaotix-meshes
python tools/project_chaotix_frame.py /path/to/port.zip --act 1 --out chaotix-act1-frame.json
python -m unittest discover -s tests -v
```

## Verified source data

| Act | Stage dimensions | Source objects | Static mesh objects | Vertices | Faces |
|---|---:|---:|---:|---:|---:|
| 1 | 2304 × 2304 | 1,017 | 1,014 | 16,676 | 4,169 |
| 2 | 1536 × 1536 | 1,009 | 1,006 | 16,484 | 4,121 |
| 3 | 2304 × 2304 | 1,021 | 1,018 | 9,632 | 2,408 |
| 4 | 1536 × 1536 | 423 | 420 | 6,600 | 1,650 |
| 5 | 2304 × 2304 | 699 | 696 | 6,404 | 1,601 |
| **Total** | — | **4,169** | **4,154** | **55,796** | **13,949** |

The supplied BonusEntry source currently uses a 30-ring threshold. The requested port must use **150 or more rings at a checkpoint**. The five Acts have 12 × 252 foreground chunk maps and refer to chunk IDs 0 and 386–393. StageConfig maps object IDs 1–7 to Bonus Stage, Dust Cloud, Block, Ring, Wall, HUD and Background.

## 3D projection / texture findings

The source BonusStage object starts with world translation (2304, -2304, 8000), projection (200, 200), and a 320 × 240 logical screen. `Draw3DScene()` calls the source CPU transform, sorts faces by average transformed Z descending, then perspective-projects each positive-Z vertex. The call resolves its texture sheet from `scriptInfo->spriteSheetID`; BonusStage.ObjectStartup loads `Data/Sprites/Chaotix/Display.gif` (512 × 512), which matches the face UV coordinates.

At that initial reference pose, the projection tool emits 11,917 faces across the five Acts; no faces cross the near plane. It applies the strict +/-44 block side-face hiding rule and exports UVs/colors. See `ChaotixBonus/projected_frame_summary.json` for per-Act results.

## What is still not ported

This is not yet an installable Mod. The current projection output is a static reference frame, not a live scene. It does not simulate active-column/draw-distance filtering, camera motion, animation, player physics, collision, ring pickup, springs, breakable blocks, barrier effects, exit logic, audio, or return/save state.

## S3AIR triangle mesh bridge (engine integration phase)

The current branch now adds two frame-collected Geometry types and routes them through both game renderers:
- `TEXTURED_MESH`: triangles with screen-space pixel coordinates and normalized 0..1 UVs, textured from a loaded PNG `ComponentSprite`.
- `VERTEX_COLOR_MESH`: triangles with per-vertex RGBA32 colors.

Lemon declarations and native bindings (UV packing: high 16 bits U, low 16 bits V):
```lemon
Renderer.drawColorTriangle(40.0f, 40.0f, 0xffe08000, 120.0f, 40.0f, 0xffe08000, 80.0f, 120.0f, 0xffe08000, 0x7000)
Renderer.drawTexturedTriangle("Chaotix.DisplayBlock", 40.0f, 40.0f, 120.0f, 40.0f, 80.0f, 120.0f, 0x00000000, 0xffff0000, 0x8000ffff, 0x7000)
```

The textured call only resolves PNG-backed `ComponentSprite` keys; palette GIF/BMP sprite entries are deliberately rejected rather than incorrectly sampled as RGBA. For the Bonus 3D art, the source `Display.gif` still needs a separately converted/repacked PNG sprite entry before textured triangles can display it. The queue is capped at 32,768 triangles per simulation frame and batches adjacent calls with the same sprite key and render queue. Software rendering clips to the active viewport; OpenGL uses the same UV and color vertex formats through the existing mesh VAO.

The bridge is source-integrated but not yet certified by a completed C++/Android build. The last observed Android workflow attempt was cancelled during host game-data packer CMake configuration, before APK compilation; it did not report a C++ error. A rerun was requested. This is not an installable Mod yet: it still lacks camera/update logic, active-column culling, 3D object dynamics, collision, player movement, rings/springs/barriers/exit gameplay, and save/return handling.
