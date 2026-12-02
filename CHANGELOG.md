# Changes

## Unreleased

- **Cel Shading** (Effects tab, off at start): a drawn look for the world. Inked outlines around characters, buildings and
  scenery, with finer lines on folds of the ground and on far shapes, and light and shade painted in a few flat tones. Menus
  and names are not affected (`native.cel`). It works with the game's own light and with path tracing, with DLSS and FSR,
  and on frame generation's frames; flat screen only, not in VR. Written and sent by
  [AssortedGoods](https://github.com/AssortedGoods) ([#4](https://github.com/KraturLabs/XIris/issues/4)).

## 1.0.3

- **AMD FSR** beside NVIDIA DLSS, on any graphics card: FSR's **Native AA** smooths edges at full resolution in DLAA's place,
  and its Quality, Balanced and Performance modes upscale as DLSS's do. The settings panel's DLSS tab is now **Upscaling**,
  with an **Upscaler** setting: Automatic (DLSS where it runs, else FSR), NVIDIA DLSS or AMD FSR (`native.upscaler`). Path
  tracing still needs DLSS.
- **AMD FSR Frame Generation** beside NVIDIA's: 2x on any graphics card, shown by XIris with the interface and names laid
  over each frame, as NVIDIA's are. A **Frame Generator** setting picks Automatic (NVIDIA's where it runs, else AMD's),
  NVIDIA's or AMD's (`native.framegen_by`).
- `xiris.log` and `/look status` name the upscaling mode as the panel does: Native AA with FSR, DLAA with DLSS.
- The download has three more files, AMD's signed `amd_fidelityfx_loader_dx12.dll`, `amd_fidelityfx_upscaler_dx12.dll` and
  `amd_fidelityfx_framegeneration_dx12.dll`: they go beside `d3d8.dll` with the others. [LICENSING.md](LICENSING.md) adds a
  permission for AMD's FidelityFX, worded as the one for DLSS.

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
