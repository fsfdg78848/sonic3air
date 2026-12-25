# Chaotix Bonus five-Act Mod prototype v0.11

An experimental, source-only S3AIR Mod package adds Chaotix Bonus as an extra zone in the existing Act Select screen. The package itself is distributed separately as `Chaotix_Bonus_Five_Act_Port_v0.11.zip`; its local converter reads the user's own `port.zip` and creates binary/media assets on-device.

## Entry path

- Act Select functions extended: `ActSelect.GetNumZones`, `GetZoneName`, `GetNumActs`, `TranslateZoneAct`, `GetZonePreviewKey`, and `GetNumZonePreviews`.
- Appends `Chaotix Bonus` with five selectable acts; custom zone/act IDs use `0x7e00`–`0x7e04`.
- Dispatches the custom choice through `EntryFunctions.actSelect`, with S3AIR's `GameModeControlLoop` entry frame and `LevelSelect.startGame()` initialization; all normal zones still route to `base.EntryFunctions.actSelect()`.
- Uses a 480×80 Act Select preview, matching the existing S3AIR preview card dimensions.
- Leaving the experimental scene returns to Act Select. It does not yet return to a previously running normal-stage checkpoint.

## Five-Act camera / projection results

The model uses the candidate geometry-space Y sign (`-(objectY >> 16)`) because the source vertex construction applies `FlipSign(object3D.ypos)`, while the literal culling expression compares the opposite sign. The first camera update computes layer `-13` from world Z 8000, player Z offset 380, and layer spacing 6.

| Act | Active Blocks | Active Walls | Active Rings | Active total | Projected faces | Triangles | Near-plane skips |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 155 | 17 | 0 | 172 | 786 | 1,572 | 0 |
| 2 | 85 | 7 | 19 | 111 | 449 | 898 | 0 |
| 3 | 24 | 8 | 22 | 54 | 150 | 300 | 0 |
| 4 | 18 | 20 | 50 | 88 | 160 | 320 | 0 |
| 5 | 24 | 8 | 22 | 54 | 150 | 300 | 0 |

These counts were measured from the supplied `port.zip`. The literal unflipped-Y culling expression returns zero candidates in all five Acts on the first updated layer. The geometry-space sign is a candidate port correction, not yet proven against a running original RSDKv4 game.

## Gameplay prototype

The Lemon prototype adds four-direction acceleration/deceleration, gravity and terminal fall speed, player animation state, active-object camera/culling, perspective projection, Ring pickup and sparkle frames, Block/Wall overlap checks, Block reward/break/damage/exit/spring/shield responses, ring drain and an exit timer. It also draws five 8-sprite orbit bands (40 particles), the center texture, main vortex and palette PNG variants.

The offline Python model adds a frame-stepped camera/player/collision simulation. A 120-frame input sequence (up 40, right 40, down 40) was evaluated for all five acts.

## Validation and limitations

- 26 offline Python tests pass. The helper was run against the supplied archive and generated 42 background palette variants, Display texture, 480×80 preview, and five Act raw-data files; it also copied `BonusStage.ogg` with LoopStart 1400469 in the local test folder.
- ZIP package CRC and source-only media exclusions were verified.
- Lemon delimiters and static Mod structure are checked, but **the Lemon program has not been compiled or loaded in the Android app**.
- The candidate Y correction is unverified in the original runtime.
- The offline model sorts per face; the Lemon runtime sorts whole objects by base depth. Its near-plane guard conservatively skips an entire object if any vertex is behind the camera.
- Collision uses approximate AABBs, not the exact source face/vertex tests. Character-specific rows, shield overlays, Dust Clouds, sound effects, slow palette fade, and full dynamic player-driven palette direction are incomplete.
- The 150-ring checkpoint trigger from a normal stage is not implemented. The current entry is intentionally via Act Select.
- No APK rebuild was made; this Mod uses the triangle renderer bindings already on the project branch.

Run the offline tests with `python -m unittest discover -s tests -v` from the package root.