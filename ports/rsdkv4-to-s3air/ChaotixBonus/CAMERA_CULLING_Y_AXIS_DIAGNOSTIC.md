# Chaotix Bonus camera/culling Y-axis diagnostic

The offline diagnostic tool is in this directory as diagnose_chaotix_visibility.py. Run it with the user's local port.zip:

```sh
python diagnose_chaotix_visibility.py /path/to/port.zip --out chaotix_culling_y_diagnostic.json
```

The source ObjectStartup pose is worldzPos=8000, player.zOffset=380, layerSpacing=6. The first ObjectUpdate computes currentLayer=-13. The literal Block/Wall/Ring culler compares positive object3D.ypos, while the geometry setup applies FlipSign(object3D.ypos) when creating vertex Y. At the first updated camera pose, the literal source predicate selects zero objects in all five Acts. Applying the vertex-space Y sign produces candidate counts 172 / 111 / 54 / 88 / 54 for Acts 1–5.

The geometry-Y variant is a candidate port correction, not a proven original-game fix. It must be checked against an original RSDKv4 scene or an actual S3AIR converted scene before becoming the live culler. Previous counts 122 / 91 / 79 / 33 / 79 describe the startup setup call before the first update only.

Tests: python -m unittest discover -s tests -v
