# Chaotix Bonus — RSDKv4 port status

**Current phase: parser + static mesh projection + source-faithful camera/culling reference + opt-in animated background/music smoke test v0.9.2. Not yet playable.**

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


## Camera and visibility-culling reference added

A separate Python reference model now mirrors the original `BonusStage.txt` camera and culling equations:

- World translation advances by `player.xvel/yvel/zvel >> 7`.
- `currentLayer` is computed from the negated `worldzPos - player.zOffset` divided by `layerSpacing * 96`.
- The two-column rollover uses `chunkCount = stage.height / 128 / 3` and the original `chunkCount * currentLayer > 255 - chunkCount` condition.
- Blocks, Walls and Rings are active only inside the source half-open X-column interval and strict six-layer Y distance. Dust Clouds remain outside that culling loop.

At the startup `Block_SetupBlocks()` pose (`currentColumn=0`, `drawnLayer=0`), the source predicate selects 122 / 91 / 79 / 33 / 79 objects for Acts 1–5. The full per-type totals are in `initial_culling_summary.json`.

Six new tests pass for signed division, layer calculation, signed camera shifts, column boundaries, the strict Y cutoff, and column rollover. This is offline source-logic validation only; the camera has not yet been ported into a live S3AIR Lemon scene, and it does not validate 3D rendering, player movement, collision, or on-device visuals.

**Important source quirk:** the source's explicit `stage.updateBlocks = true` line inside the column-wrap branch is commented out. The reference preserves this behavior; the S3AIR runtime port will need an explicit decision about forcing a geometry rebuild when the active column changes.


## Animated background and music smoke test v0.9.2

The user's on-device v0.8.1 screenshot confirmed that cropped PNG textures render through the new textured-triangle path with the expected UV mapping and alpha transparency. The next opt-in smoke-test package reconstructs the `Background.txt` sprite layout:

- One 512×376 base frame and one 256×256 center frame.
- Five orbit bands × eight sprites: three 8×8 bands, one 6×6 band, and one 4×4 band.
- 42 textured quads / 84 triangles submitted per frame.
- The preview follows the source's five angle/radius formulas, but uses a fixed per-frame step because it is not running inside the Bonus Stage and has no source `player.zvel` value.
- The source palette rotations/fades still need an implementation.

Music integration uses the supported S3AIR Mod `audio/audio_replacements.json` registration path. The custom key is `chaotix_bonus_stage`, registered as `Music` with loop start `1400469` samples, and Lemon starts it with `Audio.playAudio(key, 0x00)`. The Mod's audio option is opt-in; when switched off, it restarts the previously active channel-0 key from the beginning because the current script API does not restore the exact prior playback position.

The v0.9.2 archive contains code/configuration only, not the game's original sprite/audio media. `tools/prepare_mod_assets.py` locally crops the user's own `port.zip` frames and optionally copies their OGG into the local Mod folder. Four Python helper tests pass; the Lemon script has not yet been compiled/loaded in-game. No APK rebuild is required for this Mod-only phase because no engine or Android build files were changed.


## On-device recording findings and preview lifecycle fix (v0.9.3)

A 19.7-second Android screen recording shows the vortex background and orbit particles visible in-game, while also remaining visible over the S3AIR main menu and a later ordinary level. This is explained by the v0.9.2 global post-update hook and persistent option values; it is not evidence that the background object is correctly scoped to a Chaotix scene.

The v0.9.3 smoke-test Mod adds explicit preview lifecycle state:
- Arm only in `Game.isNormalGame()`.
- Capture `global.zone_act` when the preview starts.
- Deactivate and block re-arming on main-menu entry or any zone/act change.
- Require both preview options to be off before re-arming in another level.
- Stop the Chaotix audio key on scene exit only if that key still owns channel 0; do not restore the previous stage's music over the menu/new-stage soundtrack.
- When manually disabling music in the same stage, restore the previous channel-0 key from its beginning, not its prior playback position.

The video contains a non-silent AAC stream, but the mix cannot confidently identify `BonusStage.ogg`; music therefore remains unverified. A large lattice-like mesh/wall enters the frame during the recording; it needs visibility, clipping and occlusion review before calling it a rendering defect.

The v0.9.3 helper and lifecycle reference tests pass **10/10**. This also adds a regression test for the v0.9.2 interactive CLI print-path NameError; the fix was verified with the actual supplied archive, generating five RGBA PNGs and copying the OGG + loop-point registration into a temporary Mod folder. The Lemon script still needs actual in-game load verification. The preview remains separate from the playable five-Act port: it does not add Chaotix player physics, collision, checkpoint entry/return, or stage-state restoration. This update is Mod-only and does not require rebuilding the APK.


## Background palette animation preview v0.10

The v0.9.3 screen recording's lattice-like blue pattern was initially suspected to be a large Wall mesh. Inspection of the source GIF and the exact crop used by `Background.txt` proves it is the intended fully opaque 256×256 center frame (source rectangle `(0,512)-(256,768)`) visible through the vortex's transparent center. It is not evidence of an OpenGL/SoftwareRenderer wireframe defect.

The v0.10 Mod package restores three source palette rotations through locally generated RGBA variants:
- Main vortex indexes 225–236: 12 variants, one step every 20 preview frames.
- Center frame indexes 209–220: 12 variants, one step every 16 frames.
- Particle indexes 241–246: 6 variants, one step every 40 frames.
- Palette index 0 stays transparent. 42 PNG variants are generated from the user's own local `port.zip`; the release archive contains source/config only.

Sixteen unit tests pass, covering these rotations, palette wrap, RGBA crop sizes/alpha, audio registration, CLI output, and preview lifecycle. The source slow palette fade 225–240 and `player.zvel`-driven reverse direction remain unimplemented. The Lemon script still needs an in-game Android load test. This does not yet implement the five Act meshes, active-object 3D renderer, collision, player movement or the >=150-ring checkpoint entry.


## First-update camera/culling Y-axis diagnostic

A separate parser was run on the supplied archive. Source ObjectStartup values are `worldzPos=8000`, `player.zOffset=380`, `layerSpacing=6`; the first ObjectUpdate calculates `currentLayer=-13`. The literal Block/Wall/Ring culling predicate then selects zero objects in all five Acts. The geometry setup itself applies `FlipSign(object3D.ypos)` when creating vertex Y, but the culling predicate compares unflipped Y. If that same geometry-space sign is applied to culling, the first-updated candidate counts are 172 / 111 / 54 / 88 / 54 for Acts 1–5.

This strongly indicates a source coordinate-convention mismatch. It has **not** been treated as a verified fix: the geometry-Y candidate is isolated in an offline diagnostic and must be checked against an original RSDKv4 running scene or the future S3AIR converted scene before going into the live culler. The previous startup counts (122 / 91 / 79 / 33 / 79) remain counts for the initial setup call before the first update, not for the first updated camera state.

The recording's blue lattice-like patch is separately identified as the opaque 256×256 center texture from Background.gif, not a wall mesh.


## v0.10 package and diagnostic validation

The standalone Mod package v0.10 locally prepares 42 RGBA PNG palette variants from the user's indexed Background.gif: 12 main-frame variants for indexes 225–236, 12 center-frame variants for 209–220, and six variants for each of the three particle frames for indexes 241–246. The local helper was run against the supplied port.zip; it generated the PNGs and copied BonusStage.ogg with LoopStart 1400469. The package unit suite passes **18/18**. This validates the Python resource generation and static sprite-key references only; it does not compile the Lemon script or verify runtime audio/visual behavior.

The new `tools/diagnose_chaotix_visibility.py` compares both culling Y conventions from the actual Act binaries. Its four focused tests are intended to run with the existing tool suite. The geometry-Y result remains a candidate correction, not a final live culling implementation.


## Five-Act Act Select + dynamic scene prototype v0.11

A source-only Mod template is available as the experimental v0.11 five-Act package. It appends Chaotix Bonus to Act Select with five Act choices and dispatches custom IDs `0x7e00`–`0x7e04` through an independent call frame. Existing S3AIR zones continue through the base Act Select handler. The custom scene returns to Act Select.

The local asset converter reads the user's own `port.zip`; creates five Act raw-data files, Display/preview PNGs, 42 palette-cycle PNGs, five orbit bands (40 particles), and optionally the original BonusStage.ogg plus loop registration. No original GIF/OGG or generated binary scene data is bundled in the source ZIP.

With the candidate geometry-space Y sign, measured active Block/Wall/Ring counts are 172 / 111 / 54 / 88 / 54 for Acts 1–5. The offline perspective model produces 786 / 449 / 150 / 160 / 150 projected faces, with zero near-plane skips in the initial pose. A 120-frame movement/camera sample ran for all five Acts. The Lemon prototype adds directional controls, gravity, animation, object interactions and approximate AABB collision.

**Validation:** 26 offline Python tests pass; the local helper was executed against the supplied archive, the Mod ZIP passed CRC validation, and original source media was excluded. Lemon compilation and Android in-game loading have not been performed. The Y-axis correction remains a candidate, collision remains approximate, whole-object sorting is used by Lemon, and the normal-stage >=150-ring checkpoint hook is not yet implemented. See `ChaotixBonus/FIVE_ACT_PORT_V0_11.md` and `ChaotixBonus/five_act_validation_v0_11.json`.
