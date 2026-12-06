# Settings

Use the panel: `/xiris` in Ashita or `//xiris` in Windower opens and closes it, `/xiris <tab>` opens it on a tab
(`/xiris dlss`, `/xiris vr`), `/xiris fps` shows the FPS counter. XIris draws the panel itself, so it is the same under
Ashita and Windower; the small `xiris` add-on only passes the command on and says which character is logged in. The
panel shows what your PC can use; a row that cannot act is greyed with the reason beside it. What you change is
remembered **for each character**, in `xiris\settings\characters\<name>.txt` beside `d3d8.dll`, and applied whenever that
character logs in (before you log in, changes last until you do: not saved). Each row's help (hover over its `(?)`) says what
it does. Right-click a setting to put it back to its default. **Reset to Defaults**, at the bottom, puts every setting
back at once (it asks first); the VR tab's headset placement settings are kept. **Copy From**, beside it, gives this
character another character's settings. While the mouse is over the panel, its clicks and wheel stay with the panel and
never reach the game. Where you drag the panel is kept in `xiris\settings\panel-layout.ini`.

A few settings also switch from the chat, without opening the panel (in Windower, `//xiris`). Each is kept for the
character, as a click in the panel is, and reaches only the game it is typed in:

| Command | Setting |
| --- | --- |
| `/xiris off`, `/xiris on` (or `/xiris graphics off`, `on`) | XIris Graphics. Off shows the game's own picture: everything XIris adds waits, except V-Sync, HDR, Max FPS and Maximum LOD |
| `/xiris preset off`, `low`, `medium`, `high`, `ultra` | Quality Preset. Off: none of XIris's added lighting (shadows, GI, local lights, AO, volumetric lighting, and path tracing with them) |
| `/xiris pt off`, `/xiris pt on` | Path Tracing. Where it cannot run, its row in the panel says what it needs |
| `/xiris cel off`, `/xiris cel on` | Cel Shading |
| `/xiris hdr off`, `/xiris hdr on` | HDR, while Windows' HDR is on for the screen |

Several games at once (multiboxing) each keep their own settings: a change in one game never reaches another, even when
they all start from the same folder. A character who has no saved settings yet starts from the ones saved before XIris
saved per character (`settings.txt`, in the same folder).

Updating from 1.0.x, where the add-ons drew the panel: the settings they saved (Ashita's `config\addons\xiris`,
Windower's `addons\xiris\data`) come over by themselves the first time the new add-on loads; nothing already in
`xiris\settings` is replaced. With neither add-on, `panel` lines in `look-command.txt` reach the panel too (`panel`,
`panel sun`, `panel character <name>`).

## Quality presets

The Display tab's **Quality Preset** sets the lighting XIris adds, in one step. It never changes DLSS, Frame Generation, Path
Tracing on or off, Max FPS or the look's own sliders (intensities, colors, darkness). XIris starts at **Off**: the game's own
lighting, with XIris's sharper picture and frame rates; Low to Ultra add XIris's lighting at that level. Change any of their
settings afterwards and the row says Custom; that change is kept at the next start. Off after a level keeps that level
under it: switch Sun & Moon Shadows on again (the Sun & Moon tab) and it is back, at the next start too.

| | Low | Medium | High | Ultra |
|---|---|---|---|---|
| Sun & moon shadows | hard edges, foliage and fence shadows | soft edges, foliage and fence shadows | as Medium | as Medium |
| Global Illumination (GI) | off | on | on | on |
| Ray-traced local lights | off | the nearest 32, hard shadows | all lamps in view, soft shadows | farthest draw distance |
| Ambient Occlusion (AO) | off | on | on, characters too | on, characters too |
| Volumetric lighting | off | off | on | on |
| Maximum Level of Detail (LOD) | off | on | on | on |
| Path tracing (when on) | 1 bounce | 1 bounce | 2 bounces | 3 bounces, 2 lights sampled per pixel |
| VR lens edge optimization | 25 degrees | 35 degrees | 45 degrees | off (every pixel in full) |

## The tabs

| Tab | What is there |
|---|---|
| Display | XIris Graphics (off: the game's original look, to compare), Quality Preset, V-Sync, HDR (while Windows' HDR is on for the screen: menus, chat and names at Paper White, Windows' own SDR content brightness at start), Max FPS (Match Display at start; the game keeps its normal speed at any rate), Background FPS, FPS Counter (`/xiris fps`), Panel Size (100%: as big as Windows' display scaling makes other programs), Language (PC-wide in `xiris\settings\language.txt`, kept across characters and Reset to Defaults; Auto follows Windows' display language; ships with English, Simplified Chinese and Japanese in `xiris\lang\`, with optional user overrides in `xiris\settings\lang\<code>.txt` and `/xiris lang auto\|en\|zh\|ja`), Cutscene Speed, Render Scale, Maximum Level of Detail (LOD), Anisotropic Filtering, Sharpening |
| Upscaling | Upscaler: Automatic (DLSS where it runs, else FSR), NVIDIA DLSS or AMD FSR; its modes: Off (at first start), DLAA (FSR: Native AA), Quality, Balanced, Performance; Reduce Particle Ghosting; Frame Generation and its Frame Generator: NVIDIA's (2x on RTX 40 and newer, 3x and 4x on RTX 50, with NVIDIA Reflex on while it runs) or AMD's FSR (2x, on any card) |
| Sun & Moon | Sun & Moon Shadows, Use Shadow Maps (automatic on cards without ray tracing), foliage and character shadows (the Low preset includes foliage and uses hard edges), Enhanced Sun & Moon Lighting, terrain shading, sunlight in covered areas, path tilt, night darkness, soft shadows, sunrise and sunset, Material Maps |
| GI | Global Illumination: its intensity, skylight, secondary bounces, color bleeding, lamps in GI; Ambient Light Through GI and Minimum Brightness; character self-glow |
| Shadows & AO | Shadow darkness, character shadow darkness, baked shading; Ambient Occlusion (AO): intensity, radius, characters |
| Local Lights | Ray-Traced Local Lights: which lamps give light, intensity, range, source size, draw distance; spell and ability lighting; light halos |
| Path Tracing | Path Tracing (NVIDIA Ray Reconstruction removes its grain with DLSS, XIris's own grain filter with FSR) and its own upscaling mode, light bounces, character brightness, local light sampling, the sky; reflections and water reflections |
| Effects | Volumetric lighting, ground mist, weather-based fog, god rays, the game's distant glows and lamp glow cards, PS2-style gear shine; Cel Shading (off at start): inked outlines with their strength, width, detail lines and distance, and flat shading with its number of tones |
| Experimental | Settings still being tried, kept between starts. Game's Daylight Layers (off at first start): the see-through sunlit copies of the floor and walls the game lays at doorways, cave mouths and tunnels to fake daylight. Drawn over XIris's own light they show as straight seams, bright patches and pale decals; off, XIris's light alone lights that stone. The game's moving water, sand and smoke are drawn either way. Needs Enhanced Sun & Moon Lighting |
| Diagnostics | Every diagnostic view (the light's parts, GI's probes, where no sky is seen, the shadow check, motion and depth, generated frames), light sources, material map coverage, and switches for comparing. Each turns on what it needs while it shows and puts it back after; they reset at every start |
| VR | XIris VR's headset: VR DLSS, lens edge optimization, Spacewarp, VR render scale, the menu panel, names and the camera. Greyed when you play flat |

With XIris Graphics on, the shadow method determines which lighting controls can run. On a graphics card without ray
tracing XIris uses shadow maps on its own; on one with ray tracing, Use Shadow Maps on the Sun & Moon tab chooses them.

| Feature | Sun shadows off | Shadow maps | Ray tracing |
|---|---|---|---|
| Scenery, foliage, fence and on-screen character shadows | Off | Available | Available |
| Soft edges and shadow darkness | Off | With Enhanced Sun & Moon Lighting | With Enhanced Sun & Moon Lighting |
| Volumetric lighting, ground mist, weather-based fog and god rays | Off | Available (volumetric lighting in sunlit zones) | Available (volumetric lighting in sunlit zones) |
| Foliage self-shadow strength | Off | Filtered automatically | Adjustable with enhanced lighting and foliage casting |
| GI with Character Self-Glow, ambient occlusion, ray-traced local lights with Lamp Glow Cards, and path tracing | Off | Unavailable | Available with their usual prerequisites |
| Cel shading in flat mode, distant glows, PS2-style gear shine, light effect draw distance, the motion and depth views, and the held time of day | Available | Available | Available |
| DLSS and FSR upscaling | On supported hardware | On supported hardware | On supported hardware |

The old tab words still open their tabs (`/xiris sun`, `bounce`, `shade`, `lamps`, `traced`, `checks`), and so do the new
ones: `/xiris gi`, `shadows`, `ao`, `lights`, `pt`, `diagnostics`.

Path Tracing needs an upscaling mode: one on the Upscaling tab, or one picked in Path Tracing Upscaling Mode (which works
with the Upscaling tab Off). With DLSS as the upscaler, NVIDIA Ray Reconstruction removes the grain; with FSR, XIris's own
grain filter does it before FSR upscales the picture, on any graphics card with ray tracing. The Ray Reconstruction Model
row is greyed with FSR. **AMD Ray Regeneration** (off at first, `native.rt_traced_regen`) lets AMD's own grain remover do it
instead with FSR, on Radeon RX 9000 cards and newer under Windows 11; elsewhere XIris's filter runs, and the row says so. It has
not yet been tested on such a card.
If it is switched on but cannot run, the row under it names what is missing.

If ray-traced lighting and upscaling stop, the panel says so. They start again by themselves within a minute, or at once with
the button.

## The settings file

XIris needs no settings file. For problem solving, a text file `xiris.ini` beside `d3d8.dll` can change how it starts, one
`key = value` per line:

| Key | Values | |
|---|---|---|
| `backend` | `d3d12` (default), `native` | `native` hands the game Windows' own Direct3D 8, to compare. |
| `native.vsync` | `0` (default), `1` | Vertical sync from the first frame. |
| `native.hdr` | `0` (default), `1` | HDR output from the first frame, while Windows' HDR is on for the screen. |
| `native.hdr_white` | `0` (default: Windows' own), or 80 to 480 | HDR's Paper White in nits: where the game's white goes. |
| `native.hdr_peak` | `0` (default: the screen's own), or 200 to 10000 | HDR's Peak Brightness in nits: the most XIris lighting's highlights reach. |
| `native.hdr_sun` | `1` to `3` (default `1.5`) | HDR's Sunlight Brightness: sunlit and moonlit surfaces at this many times the game's light, shadows as they are (`1`: as the game draws it). With XIris lighting, not yet with Frame Generation. |
| `native.hdr_sky` | `1` to `3` (default `1.5`) | HDR's Sky Brightness: the open sky at this many times the game's (`1`: as the game draws it). With XIris lighting, not yet with Frame Generation. |
| `native.fps_limit` | `screen` (default), `off`, or 20 to 1000 | The frame limit from the first frame. |
| `native.nvidia_dir` | a folder | Where `nvngx_dlss.dll` (and `nvngx_dlssd.dll`, `nvngx_dlssg.dll`) is, when it is not beside `xiris-helper.exe`. |
| `native.upscaler` | `auto` (default), `dlss`, `fsr` | Which upscaler runs the upscaling modes. AMD's files are always beside `xiris-helper.exe`. |
| `native.framegen_by` | `auto` (default), `dlss`, `fsr` | Who makes frame generation's frames: NVIDIA's, or AMD's FSR (2x, on any card). |
| `native.fsr_framegen` | `auto` (default), or a version such as `3.1` | Which version of AMD's frame generation runs. `auto`: AMD picks, on a Radeon RX 9000 its newer machine-learned one; `3.1`: the older one every card has. `xiris-helper.log` lists the versions for your card. |
| `d3d12_debug` | `0` (default), `1` | Direct3D's own checks, written to `xiris.log`. Slow. |
| `dred` | `0` (default), `1` | When the graphics card is lost, what it was doing, written to `xiris.log`; and each model's name as XIris takes it over. |
| `native.leave_models` | model names, separated by commas | Models XIris leaves to the game's own drawing. When the graphics card is lost, `xiris.log` prints this line with the models XIris took over just before. |
