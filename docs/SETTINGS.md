# Settings

Use the panel: `/xiris` in Ashita or `//xiris` in Windower opens and closes it, `/xiris <page>` opens it on a page
(`/xiris lamps`, `/xiris vr`), `/xiris find <words>` opens it on the settings those words find, `/xiris fps` shows the
FPS counter. XIris draws the panel itself, so it is the same under Ashita and Windower; the small `xiris` add-on only
passes the command on. What you change is remembered **for each character**, in
`xiris\settings\characters\<name>.txt` beside `d3d8.dll`, and applied whenever that character logs in, with or without the
add-on (before you log in, changes last until you do: not saved). XIris finds the character in the game itself; logging in
during a cutscene, it may know them only once that ends. The add-on says the name too, and its word goes first.

**Home** (`/xiris home`) starts empty. Hover over a section or a setting and click its pin. Click a filled pin
to remove it. If you pin both a section and one of its settings, removing the section keeps that setting on Home.
Drag a Home section by its title to move it. Widen the panel for two columns. Each character's pins and
layout are kept separately from shared looks in `xiris\settings\characters\<name>.txt.home`.
The header shows the game frame rate and average time per frame before frame generation.

Under **Display → Frame Rate**, **Max FPS** sets the overall limit. **Background FPS** applies when
you switch away or minimize the game. With many characters open, choose **1 FPS** for one frame
and up to 15 game updates per second, or **1 FPS (Faster Response)** for one frame and up to 30 updates.
Both pause **XIris Graphics** in the background and resume it when you switch back.

Choosing a number or **Same as Max FPS** restores drawing on every background update. **Custom**
appears when the background limits set in chat or `xiris.ini` don't match a menu choice.
You can set a separate drawing limit for the active window in chat or `xiris.ini`. Changing
**Background FPS** preserves that limit. See [frame rate settings](FRAME-RATE.md) for examples, exceptions and loading behavior.

**Zones** (`/xiris zones`) gives a zone its own settings. **+ Add** puts the zone you are in on the list; click a zone to
change its settings on the usual pages, and **Done** (at the top) goes back. Only what you change there is used in that
zone: everything else follows your normal settings, now and when you change those later. A setting put back to its normal
value is no longer the zone's own. A zone can have its own Lighting mode and nearly every other setting, upscaling, frame
generation, frame rates and DLSS 5 too. The Quality Preset, V-Sync, HDR, the headset's settings and the panel's own are the
same everywhere. Path Tracing needs upscaling: with it Off, a zone with Path Tracing uses Quality.
While you are in a zone with settings of its own, its name stands in mint at the top of the panel (click it to open them) and the
names of those settings are in mint too: changing one there changes it for that zone, and its reset mark (↺) puts it back to
your normal setting. You can change a zone you are not in, but you see it only once you are there. The cards
for where you are light up in mint. **Copy to…** gives another zone the same settings. Zone settings are kept for each character, in
`xiris\settings\characters\<name>.txt.zones`; a settings code and Copy From leave them out, and Reset All Settings keeps them.

**Caves & Indoors**, always first on that page, holds settings for every cave and indoor zone at once: the zones the game
itself lights as indoors (not Al'Taieu, which is open ground). They go over your normal settings, and a zone's own settings go
over them, so resetting a cave zone's setting puts it back to the Caves & Indoors one where there is one. **Mog House** is one
entry for every Mog House, both floors: add it while you are in one, or pick it in **Copy to…**; it counts as indoors.

The pages are down the left side. The panel shows what can act now: a setting that needs another lighting, another card
or a switch that is off is not there, and neither is a page with nothing to set. A feature's switch is on its heading:
switch it on and its settings appear under it. Point at a setting and the strip at the bottom says what it does.

**Search settings**, over the pages, finds a setting by its name or by what it does, in English too whatever the panel's
language. It finds the hidden ones as well, greyed, and the strip says what each needs. While you type, the keys stay
with the panel: your character does not move and no key bind fires. Enter, or a click outside the box, gives them back
to the game. Click a slider's number to type a value.

Putting settings back: a setting changed from its preset's value shows a reset mark (↺) after it; click it, or right-click
the setting. **Reset Group**, on a heading, and **Reset Page**, at the top of a page, are there while something under
them is changed; point at one to see what it puts back. **Reset All Settings**, on the Preferences page, puts everything
back at once (it asks first); the VR page's headset placement settings are kept. **Copy From**, beside it, gives this
character another character's look. This character keeps its own frame rate, upscaling, DLSS, frame generation and VR
settings, and HDR's switch and its two brightness values, as with a settings code. Path tracing always runs with an
upscaling mode, so copying a path-traced look turns one on (Quality) where none was. While the mouse is over the panel, its clicks and wheel stay with the panel and
never reach the game. Drag the panel by any empty spot, and its edges to resize it; its place and size are kept in `xiris\settings\panel-layout.ini`.

A few settings also switch from the chat, without opening the panel (in Windower, `//xiris`). Each is kept for the
character, as a click in the panel is, and reaches only the game it is typed in:

| Command | Setting |
| --- | --- |
| `/xiris fps` | Toggle the FPS counter |
| `/xiris fps 60` | Max FPS. Accepts `20` to `1000`, `screen` or `off` |
| `/xiris fps render 30` | Frames per second while active. Accepts `5` to `1000` or `off` |
| `/xiris fps background 15` | Background game updates per second. Accepts `5` to `1000` or `off` |
| `/xiris fps renderbg 1` | Background frames per second. Accepts `1` to `1000` or `off` |
| `/xiris off`, `/xiris on` (or `/xiris graphics off`, `on`) | XIris Graphics. Off shows the game's own picture: everything XIris adds waits, except V-Sync, Max FPS, Background FPS, drawing limits, Camera Anti-Jitter, Cutscene Speed and Ambient Light |
| `/xiris preset off`, `low`, `medium`, `high`, `ultra` | Quality Preset. `off` sets Lighting to Off (the game's own lighting); the preset picked before stays under it |
| `/xiris pt off`, `/xiris pt on` | Lighting: `on` picks Path Tracing, `off` goes back to Ray Tracing. Where path tracing cannot run, the panel's top says what it needs |
| `/xiris style classic`, `/xiris style modern` | Color Style for enhanced lighting |
| `/xiris cel off`, `/xiris cel on` | Cel Shading |
| `/xiris ambient` (on, or off when it is on), `/xiris ambient on`, `off` | Ambient Light. `/xiris ambient` alone can go on a key (Windower's `bind`, Ashita's `/bind`) to switch it with one key |
| `/xiris hdr off`, `/xiris hdr on` | HDR, while Windows' HDR is on for the screen and XIris Graphics is on |

Several games at once (multiboxing) each keep their own settings: a change in one game never reaches another, even when
they all start from the same folder. A character who has no saved settings yet starts from the look saved before XIris
saved per character (`settings.txt`, in the same folder), without its frame rate, upscaling, DLSS and frame generation.
Only the first game started from a folder starts XIris's lighting and DLSS ahead of login, when the last game there
used them; the others start them once their own character's settings ask for them.

Updating from 1.0.x, where the add-ons drew the panel: the settings they saved (Ashita's `config\addons\xiris`,
Windower's `addons\xiris\data`) come over by themselves the first time the new add-on loads; nothing already in
`xiris\settings` is replaced. With neither add-on, `panel` lines in `xiris\commands\look-command.txt` reach the panel too (`panel`,
`panel sun`, `panel character <name>`).

## Lighting and quality presets

**Lighting**, at the top of the panel, picks the lighting XIris draws: **Off (Game's Lighting)**, **Shadow Maps** (sun and
moon shadows, on any graphics card), **Ray Tracing** (traced shadows, global illumination, lamps, and AO) or **Path
Tracing** (every light traced at every pixel, the most demanding). XIris starts at Off: the game's own lighting, with
XIris's sharper picture and frame rates. Each setting keeps one value in every mode, so switching changes no value (but Path Tracing turns Upscaling Off into Quality); a
setting the chosen mode cannot use is hidden while it runs, and a page with nothing to set then is dimmed and says what it needs. On a graphics card without ray tracing, Ray Tracing and Path
Tracing are greyed and Shadow Maps run in their place; the choice is kept for a card that can.

**Color Style** under **Light & Shadow → Sun & Moon** lets you choose how enhanced lighting looks.
**Classic** is the default. It keeps FFXI's familiar brightness and color response. **Modern** combines light in linear
space and softens bright highlights on SDR screens. Both styles correct color shifts in shadows. The choice is saved
separately from the Quality Preset and works in SDR and HDR. Lighting Off always uses the game's own lighting.

**Quality Preset**, under it, sets what the chosen lighting costs, in one step: Low, Medium (at first start), High or
Ultra. It never changes the lighting mode, DLSS, Frame Generation, Max FPS or the look's own sliders (intensities, colors,
darkness). Change any of its settings afterwards and the row says Custom; that change is kept at the next start. It is
greyed with Lighting Off, and keeps its level under it.

| | Low | Medium | High | Ultra |
|---|---|---|---|---|
| Sun & moon shadows | hard edges, foliage and fence shadows | soft edges, foliage and fence shadows | as Medium | as Medium |
| Global Illumination (GI) | off | on | on | on |
| Lamps | off | the nearest 32, hard shadows | all lamps in view, soft shadows | farthest draw distance |
| Ambient Occlusion (AO) | off | on, characters too | on, characters too | on, characters too |
| Volumetric lighting | off | off | on | on |
| Maximum Level of Detail (LOD) | off | on | on | on |
| Path tracing | 1 bounce | 1 bounce | up to 2 bounces | up to 3 bounces, 2 lights sampled per pixel |
| VR lens edge optimization | 25 degrees | 35 degrees | 45 degrees | off (every pixel in full) |

## The pages

| Page | What is there |
|---|---|
| (top of the panel) | XIris Graphics (off: the game's original look, to compare), Lighting, Quality Preset |
| Display | V-Sync, Max FPS (Match Display at start; the game keeps its normal speed at any rate; loading screens, the title screen and character selection follow it too), Background FPS, FPS Counter (`/xiris fps`) and, under it, Frame Time Breakdown (where the graphics card's time goes and what holds the frame rate; one frame in eight is measured, only while it shows); Frame Generation and its Frame Generator: NVIDIA's (2x on RTX 40 and newer, 3x and 4x on RTX 50, with NVIDIA Reflex on while it runs) or AMD's FSR (2x, on any card). Without G-Sync the frames shown follow the screen's refresh, so frame generation holds the game at the refresh divided by 2, 3 or 4 (82.5 FPS at 2x on a 165 Hz screen), whatever Max FPS says; HDR (a trial, off at first, while Windows' HDR is on for the screen: menus, chat and names at Paper White (Brightness), 200 nits at first start or, with Use Windows Setting, Windows' own SDR content brightness; Peak Brightness; Sunlight and Sky Brightness); Camera Anti-Jitter (off by default, applies XICamera’s immediate wall correction with `/xiris antijitter on`, restores gradual movement with `/xiris antijitter off`); Cutscene Speed (2x to 6x; dialogue choices stay at normal speed while open) |
| Image Quality | Upscaler: Automatic (DLSS where it runs, else FSR), NVIDIA DLSS or AMD FSR; its modes: Off (at first start), DLAA (FSR: Native AA), Quality, Balanced, Performance; Render Scale. Image Sharpness (−100% soft to +100% sharp, 0% off by default), Maximum Level of Detail (LOD), Anisotropic Filtering; Draw Distance (off at first: the zone's land out to 2000 units, past where the game's camera lists stop it); Brightness, Contrast, Dark Areas (only the dark parts), Color and Warmth, -100 to +100% (0% at first: the picture as it is), for the world alone, not menus, chat or names |
| Light & Shadow | Sun & Moon (Enhanced Sun & Moon Lighting and Shadow Strength under Shadow Maps, light angle, soft shadows and their softness, terrain shadow smoothing (rock and hills outside towns; no effect on buildings or in towns other than Windurst); with Ray Tracing and Path Tracing, hills, cliffs and tall buildings always hide a low sun or moon, while the shadows of people, trees and houses stay short; Overcast Light, 0 % at first: under clouds, rain, snow and fog the light comes from the whole sky and shadows fade); Shadow Darkness, Character Shadow Darkness, Original Surface Shading; Ambient Light (off at first; with every lighting, Off and XIris Graphics off too: nothing the game or XIris lights gets less even light than its Ambient Intensity, 50 % at first, keeping its colour; in place of Windower's `game_forceambientlight` and Ashita's `/ambient`, which have no effect on the world XIris draws); Night Darkness, Moon Phase Lighting (0 % at first; nights bright around the full moon, dark around the new one), Moon Color (0 % at first; a faint tint of that day's moon), Minimum Brightness, Cave Brightness (how bright caves, rooms and covered places are, 0 to 200 %; a zone the game itself marks as a cave counts as covered throughout, and when the weather turns a zone between sunlight and cave light, XIris follows the game's blend; a line under it says what XIris takes the zone to be); Global Illumination (its intensity, skylight, secondary bounces, color bleeding), Ambient Occlusion (AO, on characters too); with Path Tracing: light bounces, lamp sampling, Ray Reconstruction Model, AMD Ray Regeneration; Distant Lighting (on: sun and moon shadows and Global Illumination as far as the land drawn; off: they fade out by about 350 units) |
| Environmental Lighting | The zone's lamps (the lights the game places with no lamp, to fill a room or a cave, keep the game's own strength and range): Light Unlit Lanterns (the lamps the game leaves dark), intensity, Indirect Lamp Lighting (0 % leaves lamps out of GI), range, shadow softness, draw distance; Illuminated Lanterns, light halos; Avatar & Monster Glow; Character Brightness (players, NPCs and monsters, 50 to 300 %, in every XIris lighting mode). The big glows the game draws around far houses show only with Lighting Off |
| Effect Lighting | The strength of spells, job abilities, weapon skills, monster moves, pets, summons and trusts, items, crafting, weapon glows and job emotes, 0 to 300 % each, 0 % that kind's light off; whose effects give light: yours, other players', monsters' and NPCs'; range; the maximum number of lights at once |
| [Atmosphere](GRAPHICS.md#atmosphere) | Volumetric Lighting, Enhanced Light Shafts (off by default), Sun Glare (0% by default), Ground Mist and Weather-Based Fog. Enhanced beams fade with the weather. With Draw Distance extended, Distant Fog fades scenery into the zone's fog. Turn it off to stretch the fog to your Draw Distance. |
| Surfaces & Water | Material Detail (Trial), [Surface Reflections](GRAPHICS.md#reflections-and-materials) with optional Reflection Strength (100% recommended), and Water Reflections (0% turns water reflections off) |
| Cel Shading | Off at start: inked outlines with their strength, width, detail lines and distance, and flat shading with its number of tones |
| DLSS 5 | A trial, off at first. Where its file from NVIDIA is missing, the page says so; on another maker's card there is no such page |
| Preferences | Panel Scale (100%: as big as Windows' display scaling makes other programs), Language (PC-wide in `xiris\settings\language.txt`, kept across characters and Reset All Settings; Auto follows Windows' display language; ships with English, Simplified Chinese and Japanese in `xiris\lang\`, with optional user overrides in `xiris\settings\lang\<code>.txt` and `/xiris lang auto\|en\|zh\|ja`), Check for Updates; Expanded Texture Memory (on at first, for every character, from the game's next start: 320 MB for the game's textures and models instead of 192, where the game has 4 GB to work with; a line under it says what the game has now, or why it cannot); Share (puts a code for your look on the clipboard and shows it), Import (a box to paste or type such a code in), Copy From and Reset All Settings (Lighting goes to Off; headset placement, language, Expanded Texture Memory, Home pins and troubleshooting settings are kept). The search also finds a setting by the name it had before |
| Help & Diagnostics | Every diagnostic view (the light's parts, GI's probes, where no sky is seen, the shadow check, motion and depth, generated frames), light sources, material map coverage, and switches for comparing. Each turns on what it needs while it shows and puts it back after; they reset at every start. At the top, **Copy Report Info** puts what a report needs on the clipboard: XIris, Windows, graphics card and driver, the launcher with its plugins and add-ons, and the settings you changed, without character or folder names; the box under it shows what was copied. Frame Time shows where the graphics card's time goes, and Troubleshooting Settings takes lines of `xiris.ini`, typed or pasted (see [The settings file](#the-settings-file)) |
| VR | In the headset only: VR DLSS, lens edge optimization, Spacewarp, Run One Frame Ahead, VR render scale, the menu panel, names and the camera |

With XIris Graphics on, the lighting chosen determines which settings can run. Ray Tracing and Path Tracing always run
with Enhanced Sun & Moon Lighting, and Path Tracing also turns on Global Illumination and Lamps: their
switches are hidden then and keep their values for the other modes. In every mode characters take the sun's and the
lamps' shadows and cast their own, lit at every pixel, and the game's sunlit see-through layers are lit only where the
sun really reaches them. Trees, plants and fences cast shadows and shade themselves, and sunlight reaches covered places
through their openings. Lamps give their light from the flame you see, lamps the game leaves without a light get one
(one a lamp), and lanterns the game leaves dark are lit like their lit copies. GI follows a change at half speed, and
path tracing's sky lights by direction in the game's own sky colors. The see-through daylight patches the game paints at
doorways, cave mouths and tunnels are left out where GI lights those places, and drawn where it does not: under Shadow
Maps and under Ray Tracing with GI off. In caves they follow Cave Brightness. None of these has a switch.

| Feature | Lighting Off | Shadow Maps | Ray Tracing and Path Tracing |
|---|---|---|---|
| Scenery, foliage, fence and on-screen character shadows | Off (characters have the game's own shadows, by the game's own setting) | Available | Available |
| Soft edges and shadow darkness | Off | With Enhanced Sun & Moon Lighting | Available |
| Volumetric Lighting, Enhanced Light Shafts, Ground Mist, Weather-Based Fog and Sun Glare | Off | Available (volumetric lighting in sunlit zones) | Available (volumetric lighting in sunlit zones) |
| GI with Avatar & Monster Glow, ambient occlusion, lamps, and path tracing | Off | Unavailable | Available with their usual prerequisites |
| Lamp draw distance | Off | Available | Available |
| Cel shading in flat mode, the motion and depth views, and the held time of day | Available | Available | Available |
| DLSS and FSR upscaling | On supported hardware | On supported hardware | On supported hardware |

The words that open the pages: `zones`, `display`, `image`, `light`, `lamps`, `effects`, `sky`, `surfaces`, `cel`,
`dlss5`, `preferences`, `checks` and `vr`. The older words still find theirs: `upscaling` and `dlss` open Image Quality,
`sun`, `shadows`, `ao`, `gi`, `quality`, `pt`, `shade` and `brightness` Light & Shadow, `diagnostics` Diagnostics.

Path Tracing uses the Image Quality page's upscaling mode, as every lighting does. It cannot run without an upscaler, so while it is on
that list offers no Off, and choosing Path Tracing with upscaling off sets Quality. A character saved while path
tracing had a mode of its own keeps that mode as its upscaling mode, where path tracing was chosen. With DLSS as the upscaler, NVIDIA Ray Reconstruction removes the grain; with FSR, XIris's own
grain filter does it before FSR upscales the picture, on any graphics card with ray tracing. The Ray Reconstruction Model
row is not there with FSR; it starts at Preset E, which keeps the night's small stars that NVIDIA's default model drops. **AMD Ray Regeneration** (off at first, `native.rt_traced_regen`) lets AMD's own grain remover do it
instead with FSR, on Radeon RX 9000 cards and newer under Windows 11; elsewhere XIris's filter runs, and the row says so. It has
not yet been tested on such a card.
If it is switched on but cannot run, the row under it names what is missing.

If ray-traced lighting and upscaling stop, the panel says so. They start again by themselves within a minute (three times at most), or at once with
the button.

## The settings file

XIris needs no settings file. For problem solving, a text file `xiris.ini` beside `d3d8.dll` can change how it starts, one
`key = value` per line. Where the values are `1` and `0`, `on` and `off` work too:

| Key | Values | |
|---|---|---|
| `backend` | `d3d12` (default), `native` | `native` hands the game Windows' own Direct3D 8, to compare. |
| `native.texture_memory` | `1` (default), `0` | The game takes 320 MB at its start for textures and models instead of its own 192 MB (the panel's Expanded Texture Memory writes this line). Only where the game has 4 GB to work with. Also allows exact-size reuse of freed space in that pool on supported clients. Set to `0` to keep the game's own size and allocation rules. |
| `native.vsync` | `0` (default), `1` | Vertical sync from the first frame. |
| `native.hdr` | `0` (default), `1` | HDR output from the first frame, while Windows' HDR is on for the screen. |
| `native.hdr_white` | `200` (default), `0` for Windows' own, or 80 to 480 | HDR's Paper White (Brightness) in nits: where the game's white goes. |
| `native.hdr_peak` | `0` (default: the screen's own), or 200 to 10000 | HDR's Peak Brightness in nits: the most XIris lighting's highlights reach. |
| `native.hdr_sun` | `1` to `3` (default `1.5`) | HDR's Sunlight Brightness: sunlit and moonlit surfaces at this many times the game's light, shadows as they are (`1`: as the game draws it). With XIris lighting. |
| `native.hdr_sky` | `1` to `3` (default `1.5`) | HDR's Sky Brightness: the open sky at this many times the game's (`1`: as the game draws it). With XIris lighting. |
| `native.fps_limit` | `screen` (default), `off`, or 20 to 1000 | Max FPS from the first frame. This ceiling also applies in the background. |
| `native.fps_background` | `off` (default) or 5 to 1000 | Additional update limit when inactive. See [loading exceptions](FRAME-RATE.md) when background rendering is limited. |
| `native.render_fps` | `off` (default) or 5 to 1000 | Active frames per second. With `off`, every update draws a frame. |
| `native.render_background` | `off` (default) or 1 to 1000 | Background frames per second. With `off`, every update draws a frame. |
| `native.render_skip_ui` | 1 (default) or 0 | On skipped pictures, suppress draws and clears to a confirmed intermediate UI composition surface. Set to 0 to disable. |
| `native.render_skip_scene` | 1 (default) or 0 | On skipped pictures, ask the game to omit 3D scene drawing once XIris has identified the world picture. Set to 0 to disable. |
| `native.render_skip_models` | 1 (default) or 0 | On skipped pictures, omit the game's skeletal mesh drawing and vertex skinning. Set to 0 to disable. |
| `native.nvidia_dir` | a folder | Where `nvngx_dlss.dll` (and `nvngx_dlssd.dll`, `nvngx_dlssg.dll`) is, when it is not beside `xiris-helper.exe`. |
| `native.upscaler` | `auto` (default), `dlss`, `fsr` | Which upscaler runs the upscaling modes. AMD's files are always beside `xiris-helper.exe`. |
| `native.framegen_by` | `auto` (default), `dlss`, `fsr` | Who makes frame generation's frames: NVIDIA's, or AMD's FSR (2x, on any card). |
| `native.fsr_framegen` | `auto` (default), or a version such as `3.1` | Which version of AMD's frame generation runs. `auto`: AMD picks, on a Radeon RX 9000 its newer machine-learned one; `3.1`: the older one every card has. `xiris-helper.log` lists the versions for your card. |
| `native.helper_with_game` | `1` (default), `0` | Where the last game used XIris's lighting, DLSS or FSR, the program that makes them (`xiris-helper.exe`) starts with the game, so the lighting is on right after login and not seconds later. XIris keeps what the last game used in `xiris\settings\helper-start.txt`. Only a game started while no other runs from the same folder does this (and writes that file): with several (multiboxing), the others wait for their own character's settings. `0`: it starts when a character's settings ask for it, as in XIris 1.0.14 and before. |
| `d3d12_debug` | `0` (default), `1` | Direct3D's own checks, written to `xiris.log`. Slow. |
| `dred` | `0` (default), `1` | When the graphics card is lost, what it was doing, written to `xiris.log`; and each model's name as XIris takes it over. |
| `native.smooth_text` | `1` (default), `0` | The game's text, icons and title art are shrunk smoothly. `0`: the game's own filter, with thinner, harder-edged letters. The panel's Anisotropic Filtering is the world's alone. |
| `native.distortion_replay` | `1` (default), `0` | Spells' heat haze (Fire IV, Comet, songs) drawn in runs, and a particle's call skipped where it repeats the one before. `0`: the game's draws one by one, to compare. Off in the headset. |
| `native.leave_models` | model names, separated by commas | Models XIris leaves to the game's own drawing. When the graphics card is lost, `xiris.log` prints this line with the models XIris took over just before. |

You can also type or paste a line into the box near the top of the panel's Diagnostics page (Ctrl+V, or its **Paste** button): it shows what
the line does, and Save writes it to the file (made if it is not there; its other lines stay). The lines kept that way are
listed under it, each with a Remove button. They count for every character, from the game's next start. Click into
the box to see what it takes: `dred`, `d3d12_debug`, `native.fsr_framegen`, `native.leave_models`, `native.smooth_text`,
`native.distortion_replay` and `native.helper_with_game`; the others are typed into the file.
