# Chaotix Bonus camera and active-object reference

This note records the camera and active-object rules transcribed from the supplied RSDKv4 `Chaotix/BonusStage.txt`. The companion Python file is a reference model for tests; it is not an S3AIR runtime implementation.

## Camera translation

During `ObjectUpdate`, the source adds each player velocity shifted right by seven bits to the corresponding world translation:

- `worldxPos += player.xvel >> 7`
- `worldyPos += player.yvel >> 7`
- `worldzPos += player.zvel >> 7`

The source then derives the layer index from `FlipSign(worldzPos - player.zOffset) / (layerSpacing * 96)`. The default `player.zOffset` is 380 and `stage.layerSpacing` is 6. `drawnLayer` follows `currentLayer` when their absolute difference reaches at least one, setting `stage.updateBlocks` so the active object geometry is rebuilt.

The source wraps to the next X column when `worldzPos < 0` and `chunkCount * currentLayer > 255 - chunkCount`, where `chunkCount = stage.height / 128 / 3`. On wrap it advances `currentColumn` modulo two, resets both layer values to zero, and sets `worldzPos` to 5000. The source assignment that would explicitly set `stage.updateBlocks = true` at this point is commented out; the reference model preserves that behavior rather than silently changing it.

## Active-object culling

`Block_SetupBlocks()` applies the same visibility window to Blocks, Walls and Rings. It does not apply this culling loop to Dust Clouds.

For each cullable object, source fixed-point coordinates are shifted right by 16 bits. The active X column is the half-open interval:

`[currentColumn * stage.width / 3, (currentColumn + 1) * stage.width / 3)`

The active Y band is centered at `(drawnLayer + 4) * stage.height / 3`. The object is inside the layer window when:

`abs(y - layerCenterY) * 3 / stage.height < stage.drawDistance`

`stage.drawDistance` defaults to 6. Integer operations in the model truncate division toward zero.

## Startup reference counts

The accompanying `initial_culling_summary.json` applies the source predicate to each parsed Act at the `ObjectStartup` values `currentColumn = 0` and `drawnLayer = 0`. It counts only Block/Wall/Ring objects:

| Act | Dimensions | Total Block/Wall/Ring | Active at startup pose |
|---|---:|---:|---:|
| 1 | 2304 × 2304 | 1,014 | 122 |
| 2 | 1536 × 1536 | 1,006 | 91 |
| 3 | 2304 × 2304 | 1,018 | 79 |
| 4 | 1536 × 1536 | 420 | 33 |
| 5 | 2304 × 2304 | 696 | 79 |

These are deterministic culling counts, not a claim that the projected scene has been rendered or visually validated. They describe the startup `Block_SetupBlocks()` call before the first `ObjectUpdate` recomputes `currentLayer` from the initial world Z position.

## Validation

Run the Python tests from the `ports/rsdkv4-to-s3air` directory:

```sh
python -m unittest discover -s tests -v
```

The tests cover signed integer division, the source layer equation, signed camera shifts, strict X-column boundaries, strict six-layer Y cutoff, and the column-wrap reset. They do not test S3AIR Lemon execution, the renderer, physics, or actual on-device output.
