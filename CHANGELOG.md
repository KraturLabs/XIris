# Changes

## Unreleased

- AMD's FSR beside DLSS, for every other graphics card: its Native AA smooths the edges at full size in DLAA's place, and
  Quality, Balanced and Performance draw the world smaller and rebuild it. The panel's **Upscaler** setting picks
  Automatic (DLSS where it runs, else FSR), DLSS or FSR (`native.upscaler`). FSR needs AMD's
  `amd_fidelityfx_loader_dx12.dll` and `amd_fidelityfx_upscaler_dx12.dll` beside `d3d8.dll`. Path tracing still needs
  DLSS.
- AMD's FSR Frame Generation beside NVIDIA's: one frame between each two (2x) on any graphics card, shown by XIris as
  NVIDIA's are (the interface and names laid over each). The **Frame Generator** setting picks Automatic (NVIDIA's where it
  runs, else AMD's), NVIDIA's or AMD's (`native.framegen_by`). It needs `amd_fidelityfx_framegeneration_dx12.dll` too.

## 1.0.2

- The settings panel's Clear Saved Settings is now **Reset to Defaults**: every setting goes back to XIris's starting
  values at once (it asks first). Clear Saved Settings only stopped your changes being applied at the next start, and
  left the panel as it was.
- Right-click a setting (Windower: middle-click) to put just that one back to its default.
- `xiris.log` says more when something goes wrong. When the game crashes, the last line names the fault and the program
  it happened in (XIris, the game or an add-on loader); before, the log just stopped. A frame of a quarter second or more
  is named, with how much of it was XIris's own work. When a zone's scenery is left to the game at a zone change, the log
  says why. The log is capped: past 10 MB it becomes `xiris.old.log` and a new one starts.
- Plain coloured boxes that add-ons draw (Windower's Bars: its health, target and experience bars) show their colours
  instead of black.

## 1.0.1

- On a graphics card that can't run DLSS, none is used, whatever DLSS mode is set: an upscaling mode drew the picture
  smaller and only stretched it back.
- In VR, Spacewarp works without VR DLSS, so on any graphics card (XIris VR).

## 1.0.0

The first release.

- A Direct3D 12 renderer for Final Fantasy XI in place of its original Direct3D 8 one, with the game's artwork and
  gameplay unchanged.
- With no setup: high refresh rates at the game's normal speed, smoother movement, fewer stutters, characters no longer
  hidden in plain sight, full-detail scenery and a sharper picture.
- Optional lighting through quality presets (Off at start, the game's own lighting): ray-traced sun and moon shadows,
  global illumination, local lights, spell and ability lighting, ambient occlusion, atmospheric effects and path tracing.
- NVIDIA DLSS, DLAA and Frame Generation.
- A settings panel for Ashita and Windower.

What each of these does is in the [README](README.md); every setting is in [Settings](docs/SETTINGS.md).
