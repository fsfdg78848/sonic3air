# S3AIR RSDKv4 Conversion Workbench
This is the corrected work area for the supplied RSDKv4 source archives. The earlier folder named `rsdkv5-to-s3air` was a naming mistake; these inputs are RSDKv4 assets.

## Current phase: Chaotix Bonus Act parser
The parser at `tools/parse_rsdkv4_act.py` reads:
- `StageConfig.bin`: stage object type IDs and script paths, sound-effect names/paths, palette block.
- `Act1.bin` through `Act5.bin`: 16-bit foreground chunk map, object table, variable attribute records.
- Object positions are decoded as signed 16.16 fixed-point pixel coordinates.

Run from the repository root:
```sh
python ports/rsdkv4-to-s3air/tools/parse_rsdkv4_act.py /path/to/port.zip --out chaotix-analysis.json --export-acts chaotix-acts
python -m unittest discover -s ports/rsdkv4-to-s3air/tests -v
```

## Verified Chaotix Bonus facts
- Five Act files parse from start to exact EOF with no trailing bytes.
- Each Act has a 12 x 252 foreground chunk map (3,024 cells).
- Object counts are 1,017 / 1,009 / 1,021 / 423 / 699.
- The StageConfig object table has seven stage object types: Bonus Stage, Dust Cloud, Block, Ring, Wall, HUD and Background.
- The 128x128Tiles file contains 32,768 three-byte entries, equal to 512 groups of 8 x 8 entries.
- The level scripts build custom 3D geometry and behavior; this is not a conventional flat 2D level conversion.

## Compatibility boundary
S3AIR sample level mods map raw files through `rawdata/leveldata.json`, but those bytes must already be S3AIR/Sonic 3-compatible data. RSDK Act maps, object records, graphics and collision data need explicit conversion. The S3AIR Lemon renderer declarations inspected for this branch expose planes, sprites and rectangles, but no public mesh/vertex/face API equivalent to the RSDK 3D scene buffers. An exact 3D implementation therefore needs a native renderer extension or a deliberately designed 2D/pseudo-3D replacement.

## Gameplay requirements retained
- Chaotix Bonus entry threshold is the user's requested `rings >= 150`; the supplied RSDK script's existing threshold is 30 and must be changed during porting.
- The user wants the five Bonus Acts reachable and a return to the originating stage with player/checkpoint state restored.
- Original source scripts and binary data are not copied into this repository. This workbench is analysis code and documentation, not an installable Mod ZIP or a playable port.

## Chunk descriptor decode (phase 2)
The companion tool `tools/parse_rsdkv4_chunks.py` decodes the 3-byte entries in `128x128Tiles.bin` using the RSDKv4 loader's bit layout: visual plane, orientation, 10-bit tile index and two collision-path nibbles. In the supplied Chaotix Bonus acts, the referenced chunk IDs are `0` and `386–393`; each chunk is an 8 × 8 descriptor grid. This decoder outputs an intermediate RSDK map only, not S3AIR assets.

## Static mesh export (phase 3)
The tool `tools/export_chaotix_mesh.py` follows the source script's static vertex layout:
- Block: 8 source corners expanded to 24 per-face vertices and 6 quads.
- Wall: 4 vertices and 1 quad, with the source property-specific width/height multipliers.
- Ring: 4 vertices and 1 quad.
- Coordinates apply the source 16.16 shift, Y sign flip, 3x XY scale, 2304-unit wrap and layer-depth formula.

Run:
```sh
python ports/rsdkv4-to-s3air/tools/export_chaotix_mesh.py /path/to/port.zip --out chaotix-mesh-summary.json --export-meshes chaotix-meshes
```
The per-Act mesh output is an intermediate geometry export. It does not include UVs, dynamic updates, collisions, camera projection or player controls.
