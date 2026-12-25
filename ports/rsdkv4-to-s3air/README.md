# S3AIR RSDKv4 Chaotix Bonus conversion tools — v0.6

This package contains source-analysis, geometry conversion, and texture-conversion tools for the five Chaotix Bonus RSDKv4 Acts. The tools workspace excludes the original archive and encrypted Data.rsdk packs. A separate resources-only sprite mod is provided in the downloadable `Chaotix_Bonus_Texture_Bridge_Resources_v0.6.zip`; it registers source texture sheets but is **not** a playable S3AIR Mod.

## Tools

- `tools/parse_rsdkv4_act.py`: reads StageConfig and Act1–Act5 chunk maps/object records.
- `tools/parse_rsdkv4_chunks.py`: decodes the three-byte 128x128 chunk descriptors.
- `tools/export_chaotix_mesh.py`: exports static Block, Wall and Ring geometry using correct per-Act 1536/2304 world-wrap dimensions.
- `tools/project_chaotix_frame.py`: applies RSDKv4 wrapping, reference-camera translation, perspective projection, Block_HideFaces, UV/color materials, and far-to-near average-depth sorting.\n- `tools/convert_rsdkv4_palette_gif.py`: converts indexed RSDKv4 GIF sheets to RGBA PNG while preserving palette-index 0 transparency and source dimensions.
- `tools/chaotix_camera_runtime.py`: reference model for the RSDKv4 camera translation, layer/column rollover, and Block/Wall/Ring visibility culling.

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

The textured call only resolves PNG-backed `ComponentSprite` keys; palette GIF/BMP sprite entries are deliberately rejected rather than incorrectly sampled as RGBA. The source `Display.gif` and `Background.gif` have now been converted to PNG sprite sheets, preserving their original 512 × 512 and 512 × 1024 dimensions. Palette index 0 is encoded as alpha 0; all other palette indices remain opaque, even if their RGB value equals the index-0 magenta. The resources-only mod registers them as `chaotix_bonus_display` and `chaotix_bonus_background`. The queue is capped at 32,768 triangles per simulation frame and batches adjacent calls with the same sprite key and render queue. Software rendering clips to the active viewport; OpenGL uses the same UV and color vertex formats through the existing mesh VAO.

The engine bridge passed GitHub Actions run #204: Android Debug APK compilation succeeded, runtime asset verification passed, and required ARM64 native libraries were present. The APK was 95,171,871 bytes and was uploaded as artifact `17865589847` (https://github.com/fsfdg78848/sonic3air/actions/runs/51829931627/artifacts/17865589847). This confirms compilation and packaging only; no in-game visual smoke test has been completed. This is not an installable Mod yet: it still lacks camera/update logic, active-column culling, 3D object dynamics, collision, player movement, rings/springs/barriers/exit gameplay, and save/return handling.


## Source camera and visibility-culling reference

The camera/culling reference now translates the original `Chaotix/BonusStage.txt` update order into a testable Python model. It preserves the source's signed `>> 7` camera movement, layer calculation from `FlipSign(worldzPos - player.zOffset)`, two-column rollover condition, and the strict active-column / six-layer culling predicate used for Blocks, Walls, and Rings. Dust Clouds are not included in that culling loop in the source.

At the `ObjectStartup` pose (`currentColumn = 0`, `drawnLayer = 0`), the model counts **122, 91, 79, 33, and 79** active Block/Wall/Ring objects in Acts 1–5 respectively. These counts are only the first startup geometry-build window, before the first `ObjectUpdate` recomputes `currentLayer`; they do not prove the projected scene renders correctly.

See `ChaotixBonus/CAMERA_CULLING_REFERENCE.md` and `ChaotixBonus/initial_culling_summary.json`. Run all reference tests with:

```sh
python -m unittest discover -s tests -v
```

The source's `stage.updateBlocks = true` assignment in the column-wrap branch is commented out. The reference model records that quirk rather than silently changing the source; the S3AIR implementation must decide explicitly whether to preserve it or force a rebuild to avoid stale column geometry.


## Animated background + music smoke test (v0.9.2)

A source-only Android Mod setup package is available at the downloadable source-only Chaotix Bonus Background + Music Test v0.9.2 package. It deliberately excludes original GIF/PNG and OGG media. Its Pydroid-friendly helper reads the user's local `port.zip`, generates the five required RGBA sprite frames (preserving palette index 0 as alpha), and can optionally copy the user's own `BonusStage.ogg` into the local Mod folder.

The Mod preview draws the 512×376 background frame, 256×256 center frame, and five 8-sprite orbit bands (40 orbit sprites total): 42 textured quads / 84 triangles each frame. Music uses the custom audio key `chaotix_bonus_stage`, the S3AIR music context `0x00`, and the source loop point `1400469` samples.

This is still a renderer/audio smoke test, not a playable Bonus Stage. The stand-alone animation uses a fixed per-frame step instead of the source `player.zvel` driver; palette rotation/fade is not implemented. Four helper unit tests pass and the helper was exercised against the supplied archive. The Lemon script still requires an in-game load and audio-switching test on the phone.


## On-device recording follow-up — smoke test v0.9.3

The 19.7-second Android recording confirms that the Chaotix-style vortex background and orbit particles appear in-game. It also shows the preview leaking into the main menu and a later ordinary level. This matches the prior global `post-update-hook`: the setting remained enabled across scene changes.

The v0.9.3 Mod-only update adds a preview lifecycle latch:
- It arms only while `Game.isNormalGame()` is true.
- It records `global.zone_act` and deactivates when the game leaves normal gameplay or the zone/act changes.
- After deactivation, both preview options must be switched off before the preview can arm again in another level.
- On a scene transition it stops only the Chaotix music key if that key is still playing; it does not restore an old level track over the menu/new level music.
- Turning the music option off in the same level still restarts the previously active channel-0 key from the beginning; exact playback position is not captured.

The recording's AAC track is non-silent, but its mixed audio does not establish a confident match to the source `BonusStage.ogg`; treat music playback as **not yet verified**. The recording also shows a large lattice-like wall/mesh entering the view. Its current status is an item for 3D visibility/occlusion review, not confirmed proof of a renderer defect.

The v0.9.3 local package adds five preview-lifecycle unit tests. Combined helper + lifecycle tests: **9 passed**. Lemon has not yet been compiled or reloaded on-device. This phase changes Mod script/configuration only; no Android engine code or APK rebuild is involved.


## Chaotix Bonus background palette v0.10

Version 0.10 of the Android preview now pre-generates the source palette cycles from the user's local indexed GIF into 42 RGBA PNG variants. See `ChaotixBonus/BACKGROUND_PALETTE_REFERENCE.md` for the source rectangles, index ranges, rotation direction, and limits. The blue lattice texture in the center of the vortex is the original opaque 256×256 `Background.gif` frame, not a 3D Wall mesh.


## Camera/culling coordinate investigation

A new first-update diagnostic found a Y-axis convention mismatch between the literal Block/Wall/Ring culling expression and the Y sign used by the source vertex setup. See `ChaotixBonus/CAMERA_CULLING_Y_AXIS_DIAGNOSTIC.md`. The corrected geometry-Y counts are recorded as a candidate only and are not yet used in a live runtime.


## v0.10 palette preview and camera diagnostic

The standalone v0.10 preview package generates 42 palette-aware PNG variants locally (main vortex 12, center texture 12, three particle sheets × 6). Its package tests pass **18/18**; the helper was executed against the supplied port.zip to verify frame sizes, transparency, and local BonusStage.ogg registration. The preview restores the three discrete palette rotations, but not the slow palette fade or player.zvel-driven reverse direction. The Lemon script still requires in-game loading on Android.

A reproducible offline camera Y-axis diagnostic is now available as `tools/diagnose_chaotix_visibility.py`; its four tests compare the literal object-Y culling with the geometry-Y candidate. Do not treat the candidate as a final runtime fix until it is checked against a running RSDKv4 scene.


## Chaotix Bonus five-Act Mod prototype v0.11

The v0.11 source-only Mod adds a fifth-zone Act Select entry, five-Act raw-data preparation, a candidate geometry-space Y culler, perspective scene rendering, a first player/collision implementation, and animated vortex/orbit background. See `ChaotixBonus/FIVE_ACT_PORT_V0_11.md` and `ChaotixBonus/five_act_validation_v0_11.json` for measured results and limitations. The offline tests pass **26/26**. Lemon has not been compiled or loaded on-device, so this is an experimental integration package rather than a verified playable release.
