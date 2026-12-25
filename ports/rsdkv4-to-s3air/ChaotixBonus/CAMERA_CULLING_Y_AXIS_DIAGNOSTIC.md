# Chaotix Bonus camera/culling Y-axis diagnostic

This diagnostic was run against the user-supplied `port.zip` and the RSDKv4 `BonusStage.txt` / `Block_SetupBlocks()` logic.

## Reproduced first-update state

At ObjectStartup, the source sets `worldzPos=8000`, `player.zOffset=380`, and `layerSpacing=6`. The next ObjectUpdate calculates:

`FlipSign(8000 - 380) / (6 * 96) = -13`

The literal culling code compares positive `object3D.ypos >> 16` with the layer center `(drawnLayer + 4) * stage.height / 3`. At `drawnLayer=-13`, the literal predicate selects zero Block/Wall/Ring objects in all five supplied Acts.

However, the source geometry construction for Blocks, Walls and Rings explicitly applies `FlipSign(object3D.ypos)` before building vertex Y. Applying that same Y coordinate convention to the culling predicate produces plausible non-zero counts:

| Act | Literal source-Y predicate | Geometry-Y candidate |
|---|---:|---:|
| 1 | 0 | 172 |
| 2 | 0 | 111 |
| 3 | 0 | 54 |
| 4 | 0 | 88 |
| 5 | 0 | 54 |

The previously documented startup counts (122 / 91 / 79 / 33 / 79) are still valid for the initial `Block_SetupBlocks()` call at `drawnLayer=0`, before the first ObjectUpdate. They do not represent the first updated camera pose.

## Interpretation and next validation

This is a coordinate-convention inconsistency in the supplied source path, not yet a confirmed engine defect. The geometry-Y version is a **candidate port correction**, not a source-identical fix. Do not hard-code it into the live runtime until it is checked against the original running RSDKv4 scene or a real S3AIR scene using the converted geometry.

The separate diagnostic bundle `Chaotix_Bonus_Camera_Visibility_Diagnostic_v0.1.zip` contains a Pydroid-friendly parser, the generated reference report, and five tests. It does not change the original archive or modify the APK.