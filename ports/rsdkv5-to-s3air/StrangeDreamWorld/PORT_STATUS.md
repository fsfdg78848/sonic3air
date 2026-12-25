# Strange Dream World [SAGExpo2026] — S3AIR port status

**Status: analyzed; conversion not yet implemented.**

## Source structures observed
- `Zone01` (GHZ): 3 acts.
- `Zone02` (MZ): 3 acts.
- `Zone04` (LZ): 4 acts.
- `Zone05` (SLZ): 3 acts.
- `Special`: 8 special-stage maps.
- `Title`: one title-stage map.
- Each region has RSDK tile/chunk data, collision masks, backgrounds and an RSDK `StageConfig.bin` object/script table.
- Script overrides include `Players/PlayerObject.txt`, `Player2Object.txt`, `TailsObject.txt`, `Title/Logo.txt` and `MZ/UFO.txt`.
- `StageConfig.bin` references many base RSDK objects/enemies not overridden in this mod ZIP; those are expected to come from the matching Sonic 1 RSDK base pack.

## Required S3AIR implementation
1. Convert region maps, tile sets, collision masks and palette data.
2. Map or reimplement each referenced stage object, enemy and boss behavior in the Sonic 3 engine.
3. Port the player controller and its custom movement/animation states.
4. Convert the eight special-stage maps and their object logic.
5. Add a separate save/progression namespace and return path.
6. At Data Select, detect A held continuously for 300 simulation frames; releasing A resets the counter.

The 5-second A trigger is specified, but this workspace does not call the stock S3AIR act selector as a fake replacement for the missing Strange Dream World adventure.
