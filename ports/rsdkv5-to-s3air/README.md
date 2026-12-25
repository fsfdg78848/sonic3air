# S3AIR RSDKv5 Mod Port Workbench

This is a conversion workspace for the user-supplied `port.zip` and `v4.zip` inputs. It is **not** an installable S3AIR mod yet. Original game/mod art, music, stage binaries, and RSDK data packs are intentionally not redistributed here.

## Confirmed source inventory

- **Chaotix Bonus:** five RSDK acts, with Bonus Entry, Bonus Stage, Background, Block, Dust Cloud, HUD, Ring and Wall scripts, plus the shared Lamp Post override. Its Bonus Stage uses RSDK-specific 3D geometry and collision behavior.
- **Strange Dream World [SAGExpo2026]:** GHZ/Zone01 (3 acts), MZ/Zone02 (3), LZ/Zone04 (4), SLZ/Zone05 (3), Title (1), and Special (8). It overrides the player, player-two, Tails, title logo and MZ UFO scripts.
- **Base packs:** `Data.rsdk` (39,676,948 bytes) and `Data.s2mrsdk` (47,845,945 bytes), both encrypted RSDKvB runtime containers.

## Why this is not directly installable

S3AIR's sample level mods use `mod.json`, `rawdata/leveldata.json`, and Sonic 3-format level layout/object/ring data. The supplied mods use RSDK stage files and RSDK object scripts. Their stage files cannot be dropped into S3AIR's `rawdata/` directory, and RSDK text scripts are not LemonScript.

A playable port requires:
1. Convert each RSDK tile/chunk map and collision representation into S3AIR-compatible level data, including tile/palette remapping.
2. Rebuild object placement and behavior in LemonScript or an S3AIR-side native extension.
3. Port the custom player/physics behavior and custom stage objects.
4. Implement adventure/bonus state machines, save/return handling, and audio/graphics mappings.
5. Run the S3AIR Lemon compiler and test each route in-game.

## Required gameplay

### Chaotix Bonus
- At a checkpoint, check the ring count.
- At `rings >= 150`, enter one of the five Bonus Acts.
- Preserve the source stage, checkpoint and player state; restore them after Bonus completion.

### Strange Dream World
- On Data Select, detect A held continuously for 300 simulation frames.
- Reset the timer immediately when A is released or Data Select is left.
- Enter a separate adventure/save namespace without overwriting the normal S3AIR save.

The input trigger is straightforward to add to a Lemon `post-update-hook`; the destination adventure is not available until the RSDK stages and object runtime have been converted. This workspace deliberately does not start a stock S3AIR stage as a fake substitute.

## Build state

No installable mod ZIP or playable port is claimed by this workspace. See `inventory.json` and the individual `PORT_STATUS.md` files.
