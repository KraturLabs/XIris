# Changes

## Unreleased

- The settings panel's Clear Saved Settings is now **Reset to Defaults**: every setting goes back to XIris's starting
  values at once (it asks first). Clear Saved Settings only stopped your changes being applied at the next start, and
  left the panel as it was.
- Right-click a setting (Windower: middle-click) to put just that one back to its default.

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
