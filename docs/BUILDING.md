# Building

You need Visual Studio 2022 (or its Build Tools) with C++ and CMake, the Windows SDK 10.0.26100 or newer, Git and PowerShell 7.

```powershell
scripts\Get-Dlss.ps1   # once: NVIDIA's DLSS SDK into third_party\dlss (about 200 MB)
scripts\Build.ps1
```

The result is in `build\renderer\RelWithDebInfo`: `d3d8.dll` (32-bit) and `xiris-helper.exe` (64-bit). Without the DLSS SDK
XIris builds without DLSS. NVIDIA's `nvngx_dlss.dll` is in `third_party\dlss\lib\Windows_x86_64\rel`.

Each compile takes 2 to 6 GB of RAM, so builds run at most 4 at once, one build at a time, and first wait until a quarter of
the PC's RAM is free (at most 16 GB). `-MinFreeGB` sets another amount, 0 none.

## Packaging

```powershell
scripts\Package.ps1 -Version 1.0.2
```

This makes the download in `build\package` from the last build and a clean checkout. It needs the DLSS SDK.

## Tests

```powershell
scripts\Test.ps1
```

This builds and runs the offline tests. The add-ons' tests need LuaJIT. `-NoHelper` leaves out the only one that uses
the graphics card. The tests that search the game's code need unpacked images of `FFXiMain.dll`, which are not distributed:
pass yours with `-ClientImages`. The shader translator has its own test project in `tests\sm1test`.

## Layout

| Path | What |
|---|---|
| `src/d3d8` | The DLL's entry points and `IDirect3D8`, from d3d8to9 |
| `src/front` | Settings file, log, and patching the game's code |
| `src/native` | The renderer: Direct3D 8 on Direct3D 12 |
| `src/native/vr` | Drawing for a headset, used by XIris VR. Off unless XIris VR turns it on |
| `src/rtworker` | The 64-bit helper: ray-traced lighting and DLSS |
| `src/scene` | Model and animation formats |
| `src/vr` | What the renderer and a headset program share |
| `addons/xiris` | The settings panel (Ashita). Its tabs and rows are in `xiris_rows.lua`, the same file as the Windower panel's |
| `addons/windower/xiris` | The settings panel under Windower 4 |
| `tests` | Offline tests |
