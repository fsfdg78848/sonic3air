# Chaotix Bonus — RSDKv4 parser phase
<badge-placeholder></badge-placeholder>

**Phase 1 complete: binary inventory/parser. Playable port: not yet implemented.**

## Verified from port.zip
| Act | Foreground chunk grid | Objects |
|---|---:|---:|
| 1 | 12 x 252 | 1,017 |
| 2 | 12 x 252 | 1,009 |
| 3 | 12 x 252 | 1,021 |
| 4 | 12 x 252 | 423 |
| 5 | 12 x 252 | 699 |

All five Act files parse exactly to EOF. The StageConfig maps type IDs 1–7 to Bonus Stage, Dust Cloud, Block, Ring, Wall, HUD and Background. The main data pack contains 32,768 three-byte tile descriptors (512 blocks of 8 x 8 descriptors).

## Important source behavior
The supplied BonusEntry script currently opens after 30 rings. Port behavior must follow the user's requested 150-ring threshold instead. The source also stores the special stage through RSDK's own stage list and snapshots RAM object/player state; S3AIR needs its own safe save/restore implementation.

## Remaining Chaotix conversion work
1. Convert RSDK chunk graphics and 16 x 16 tile imagery/palette into S3AIR-compatible visual resources.
2. Convert block/ring/wall object placements and property values.
3. Reimplement the custom 3D scene geometry, movement and collision. S3AIR's currently exposed Lemon renderer API has no corresponding public 3D mesh interface.
4. Implement checkpoint interception at 150+ rings, selection across all five Acts, and robust return to the saved stage.
5. Compile Lemon, run all five Bonus Acts, and test death/quit/return cases.

See `tools/parse_rsdkv4_act.py` and the automated parser tests. Original source assets are intentionally excluded.

## Chunk decode result
The five Act maps reference chunk IDs `0` and `386–393` from a 512-chunk descriptor set. Each chunk has 64 three-byte entries. The eight nonempty referenced chunks use visual plane 1 and carry uniform orientation per chunk (0, 1, 2 or 3). Both RSDK collision-path nibbles are 3 for all descriptors in those eight chunks. This confirms the Act layer is a small repeated chunk set; most stage-specific gameplay content is carried by the 3D Block/Ring/Wall object table and scripts.

## Static 3D mesh extraction result
The geometry exporter now follows the source script's static construction formula. Verified totals:

| Act | Mesh objects | Vertices | Faces |
|---|---:|---:|---:|
| 1 | 1,014 | 16,676 | 4,169 |
| 2 | 1,006 | 16,484 | 4,121 |
| 3 | 1,018 | 9,632 | 2,408 |
| 4 | 420 | 6,600 | 1,650 |
| 5 | 696 | 6,404 | 1,601 |
| **Total** | **4,154** | **55,796** | **13,949** |

Block faces are exported as six quads with 24 face-split vertices, matching the RSDK script's per-face vertex layout. Walls and rings are each one quad. This is geometry extraction only: face UVs/colors, camera projection, view-dependent face hiding, collision, ring collection, breakable blocks, exit logic and player physics remain unported.
