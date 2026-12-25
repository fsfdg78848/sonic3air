# S3AIR Lemon triangle mesh smoke test

This is a minimal manual smoke-test recipe for the newly added triangle submission bindings. Add these calls to a temporary Lemon script mod's post-update hook and run the game with the selected custom sprite loaded.

```lemon
//# post-update-hook
function void TriangleMeshSmoke.postUpdate()
{
    // Opaque orange triangle. Pixel positions are screen-space.
    Renderer.drawColorTriangle(40.0f, 40.0f, 0xffff8000, 120.0f, 40.0f, 0xffff8000, 80.0f, 120.0f, 0xffff8000, 0x7000)
}
```

For the textured path, define a PNG ComponentSprite key (for example `TriangleMeshSmoke.Texture`) in the mod's sprite JSON and add the PNG under the mod's `sprites/` folder. Then call:

```lemon
Renderer.drawTexturedTriangle("TriangleMeshSmoke.Texture", 40.0f, 40.0f, 120.0f, 40.0f, 80.0f, 120.0f, 0x00000000, 0xffff0000, 0x8000ffff, 0x7000)
```

Each UV pair is packed into a 32-bit value: high 16 bits are U and low 16 bits are V (0..65535 maps to 0..1). Calls are collected for the current frame and sorted with the usual Geometry render queue. This test checks rendering only; it does not exercise Chaotix camera, object logic or collision. Palette-based GIF/BMP sprite keys are not supported by this initial textured mesh bridge.
