# Chaotix Bonus — S3AIR port status

**Status: analyzed; conversion not yet implemented.**

## Source structures observed
- Five RSDK acts: `ChaotixBonus/Act1.bin` through `Act5.bin`.
- Shared stage data: `128x128Tiles.bin`, `16x16Tiles.gif`, `Backgrounds.bin`, `CollisionMasks.bin`, `StageConfig.bin`.
- Custom scripts: `BonusEntry`, `BonusStage`, `Background`, `Block`, `DustCloud`, `HUD`, `Ring`, `Wall`; plus `Global/LampPost`.
- Bonus Stage and geometry objects implement RSDK-specific 3D rendering/face and collision behavior; this is not equivalent to an ordinary S3AIR level layout.

## Required S3AIR implementation
1. Convert the five act maps, tile hierarchy, background and collision masks into S3AIR formats.
2. Rebuild the custom 3D track, walls, rings and blocks with S3AIR rendering/collision APIs.
3. Implement a checkpoint gate that checks `ring_counter >= 150`.
4. Snapshot and restore the originating stage, checkpoint, timer, rings, shield and player state.
5. Test all five acts and all return/death/quit paths.

The 150-ring condition is retained as a requirement, not represented as a working hook in this analysis package.
