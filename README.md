# XIris

A new renderer for Final Fantasy XI. XIris replaces the game's Direct3D 8 with its own renderer on Direct3D 12 and adds
modern lighting, while the game keeps its artwork, animations, interface and gameplay.

**Download:** `XIris-<version>.zip` from [Releases](https://github.com/KraturLabs/XIris/releases). For VR, take
[XIris VR](https://github.com/KraturLabs/XIris-VR)'s download instead: it includes XIris.

## What it does

- **Ray-traced sun and moon light**, with soft shadows from scenery, trees and characters, and light bouncing off walls and
  ground.
- **Ray-traced lamps and torches** that light what is around them, and light from spells.
- **Path tracing** (optional), ambient occlusion and light shafts.
- **DLSS**: DLAA, Quality, Balanced and Performance, Ray Reconstruction with path tracing, and Frame Generation, on NVIDIA
  cards that support them.
- **Smooth frame rates**: a frame limit of its own with the game kept at its own speed at any rate, and faster cutscenes.
- **Full-detail scenery** at any distance, and sharper textures.
- **A settings panel in the game**: type `/xiris`. Quality presets from Low to Ultra; every feature can be set on its own.

Everything can be turned off. Without a card that can trace rays, the game's own lighting is used.

## Requirements

- Windows 11 (Windows 10 has not been tested) and a Direct3D 12 graphics card.
- [Ashita v4](https://www.ashitaxi.com/).
- Or [Windower 4](https://www.windower.net/), with a panel of its own: `//xiris` (newer, less tested).
- For ray-traced lighting: a card with DirectX Raytracing tier 1.1.
- For DLSS: an NVIDIA card that supports it.

**Tested so far:** an RTX 5090 with Ashita v4. An RTX 5080 laptop ran an earlier version without the ray-traced lighting
and DLSS. AMD and Intel graphics cards have not been tested.

## Install

1. Close the game.
2. Copy `d3d8.dll`, `xiris-helper.exe` and the three `nvngx_*.dll` files into the folder of the program that starts the game:
   the one that holds `pol.exe`, or your loader (such as `xiloader.exe`).
3. Copy the `addons\xiris` folder into Ashita's `addons` folder.
4. In the game: `/addon load xiris`, then `/xiris`. To load it every time, add `/addon load xiris` to your Ashita startup
   script.
5. Under Windower instead of steps 3 and 4: copy the `windower\xiris` folder into Windower's `addons` folder. In the game:
   `//lua load xiris`, then `//xiris`. To load it every time, add `lua load xiris` to Windower's `scripts\init.txt`. The
   panel finds XIris wherever step 2 put it.

To remove it, delete those files. If something goes wrong, `xiris.log` beside `d3d8.dll` says what happened.

XIris finds the game code it needs in the running client instead of relying on one client version. Where it can't find
something, that part is left to the game and the log says so.

## More

- [Settings](docs/SETTINGS.md)
- [Building](docs/BUILDING.md)
- [How it works](docs/HOW-IT-WORKS.md)
- [Changes](CHANGELOG.md)

## Licence and credits

XIris is by KraturLabs, free software under the [GNU GPL, version 3 or later](LICENSE), with the permissions in
[LICENSING.md](LICENSING.md) for DLSS and for the game and the programs it runs with. **If you use XIris in your project,
please credit XIris by KraturLabs and link here.**

Whose work XIris uses or builds on is in [CREDITS.md](CREDITS.md); their licences and notices, NVIDIA's among them, are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

XIris is not affiliated with Square Enix or NVIDIA and contains no game files. Check your server's rules before you use it.
