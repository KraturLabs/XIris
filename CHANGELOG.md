# Changes

## 1.0.0

The first version under the name XIris.

- The settings panel uses the usual names for graphics settings: Ambient Occlusion, Global Illumination, Volumetric
  Lighting, God Rays, Render Scale, Max FPS, V-Sync, Maximum Level of Detail and so on. Its tabs are Display, DLSS,
  Sun & Moon, GI, Shadows & AO, Local Lights, Path Tracing, Effects, Diagnostics and VR. Saved settings carry over, and the
  old `/xiris` tab words still work beside the new ones (`/xiris gi`, `ao`, `lights`, `pt`, `diagnostics`).
- Path Tracing runs with the DLSS tab Off when a mode is picked in Path Tracing DLSS Mode. When it is on but cannot run,
  the panel names only what is missing.
- Rows that do nothing with the settings in use are greyed: Minimum Light (Older Mode) and GI in Caves while Ambient Light
  Through GI is on; Shadow Strength (now on the Sun & Moon tab) while Enhanced Sun & Moon Lighting is on, and Night
  Darkness and the path tilt while it is off; Character AO without local lighting on characters. Material Maps moved to the
  Sun & Moon tab: they never needed path tracing.
- Glowing crystals give a soft blue light of their own where the game gives them none ("Crystals Give Light"), Home Point
  crystals too. Window and plant lights say what they do: they keep a light the game gives them and add none.
- "Lamp Glow Cards" (Effects tab, off at start): the game's flat glow card at each lamp, which turns with the camera and
  showed as a swinging diamond around lamps now that they give real light, can be hidden.
- Lanterns Glow From Within lights the glass alone: the glow reaches 0.4 units from the flame, so a wall lamp's bracket
  (one piece with its glass) keeps ordinary light.
- Local Light Intensity at 0 % leaves the lamps dark; before, it handed characters back the game's own (bright) lamp
  light.
- Character Shadow Darkness works with GI on (GI undid it). Under path tracing, AO and Character Shadow Darkness are
  greyed: path tracing does their work itself.
- "Original Lighting in Indoor Zones" (was "in Caves") says it only acts in zones with no sun or moon at all, and the
  panel says when the zone you are in is not one (a cave in an outdoor zone, like Qufim Island's, is not).
- Quality presets: the Display tab's "Quality Preset" (Off, Low, Medium, High, Ultra; `/look preset high`) sets the
  lighting XIris adds in one step, and never DLSS, path tracing on or off, the frame limit or the look's dials. XIris starts
  at Off: the game's own lighting, with XIris's picture and frame rates; a preset adds its lighting. Change one of its
  settings afterwards and the row says Custom ([docs/SETTINGS.md](docs/SETTINGS.md)).
- DLSS is off at the first start: pick a mode on the DLSS tab (`dlss toggle` turns DLAA on).
- With frame generation on, NVIDIA Reflex's low latency mode is on too, as NVIDIA asks: it takes back the delay that
  queued real frames add. Off again with frame generation.
- The frame limit list goes up to 165, 240 and 360.
- The Windower panel works wherever XIris is installed (beside `pol.exe` or any loader), and has the VR tab's headset
  settings too.
- `xiris.log` no longer records your folders (which can hold your Windows user name) or other players' names.
- The credits are in [CREDITS.md](CREDITS.md); the notices for every NVIDIA library in the download in
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- XIris is under the GNU GPL, version 3 or later, with permissions for DLSS and for the game and the programs it runs with
  ([LICENSING.md](LICENSING.md)), in place of the MIT licence.
- Frame generation (off at start): NVIDIA's DLSS Frame Generation makes one, two or three frames between each two the game
  draws and XIris shows them evenly between them, so two, three or four times as many frames reach the screen (the frame
  limit counts what is shown; with no limit set, the screen's). NVIDIA gets the world alone: names and menus are the real
  frame's, laid over each made frame exactly as over the real one (see-through windows show the made frame's world behind
  them), so they never smear. A made frame NVIDIA marks as not to be shown, or across a cut (a zone change, a teleport),
  is left out. Names move with their characters in made frames too (each by its own character's place), so they stay on
  them while the camera turns. On a screen without G-Sync (NVIDIA's driver says) the frames go out on its refreshes, so
  they do not tear.
  The DLSS tab's "Frame Generation" (Off, 2x, 3x, 4x), `/look framegen 2x`. It needs an NVIDIA RTX 40 card or newer (3x
  and 4x an RTX 50) and `nvngx_dlssg.dll` beside `nvngx_dlss.dll` (in the download); not in the headset.
- Spacewarp in the headset (on at start): each eye's depth and motion go to XIris VR's headset program with the eyes, and it
  shows every picture moved to the head pose of the moment it is shown and the world carried on along its own motion, at
  every refresh, so between the game's frames turning, walking and moving characters glide instead of stepping. The names
  go as a layer of their own, laid over after the world is moved. The VR tab's "Spacewarp", `/look spacewarp off`. Needs
  DLSS in the headset (its motion) and XIris VR's own headset program of the same date.
- A VR tab in the panel: the headset's DLSS mode, its lens edge and spacewarp, and XIris VR's own settings (where the menus
  hang, the size of names and the target arrow, a level horizon, the camera following your head, Recentre, the eye picture
  size), which had an add-on of their own. Shown greyed when you play flat; `/xiris vr` or `/xirisvr` opens it. In the
  headset, rows elsewhere that do not apply there (flat's DLSS mode, vertical sync, frame generation, path tracing's own
  upscaling) are greyed with the reason on their line, instead of hidden.
- No longer crashes a few seconds after arriving in some zones (Escha - Zi'Tah): a scenery model still waiting for its
  textures could be freed by the game before XIris let it go, and XIris read the freed memory. Now it reads the scene again,
  and any read of the game's scene that meets freed memory drops XIris's scene for a frame instead of closing the game.
- With path tracing, the glow around avatars and trusts no longer vanishes over the ground (shown only against the sky) or
  turns the ground behind it near black, in quiet places where the game draws no other effect before the glowing body
  (Escha - Zi'Tah's open ground). The ring is now always laid over the traced light as an effect. In the headset too: there
  a pet's or avatar's glow showed only against the sky, anywhere (each eye's picture before effects was taken after it).
  Each eye draws its glowing bodies after the rest, so a character behind a pet keeps its own light in the headset.
- Changing the headset's DLSS mode during play no longer hangs the graphics card at a large headset size with path tracing
  and spacewarp on (the picture froze; once the graphics driver took Windows down while recovering). DLSS and Ray
  Reconstruction are now made once, at the eyes' new size, instead of first at the old one; and every shared picture of the
  old set waits until the graphics card is done with it. `dred = 1` in `xiris.ini` writes the graphics card's own record of
  a hang into `xiris.log`.
- In the headset too: light from spells and abilities (it was only counted in flat), path traced water's surfaces (the headset
  never gathered them, so water showed what it had last seen flat), the dark ring around glowing characters under path tracing,
  sharpening, and "Reduce Particle Ghosting" (DLSS's effects mask, made for each eye).
- Faster in the headset among many characters: the names, damage numbers and the target arrow go into the eyes together,
  once a frame, instead of one by one (each switched the card's target three times). Among 60 characters, in one test:
  path tracing 31 to 42 frames a second, the ray-traced lighting 51 to 88.
- The frame rate box (Show frame rate, `/xiris fps`) says FPS for the game's own frames and, under it, FG for the frames
  frame generation puts on the screen, or SW for the pictures spacewarp shows in the headset.
- Sharper textures at a slant: floors, ground and walls use 16x anisotropic filtering instead of the game's nearest-texel
  shrinking, so distant cobblestones keep their shapes instead of turning into speckle. A switch in the panel.
- Sharpening after upscaling (30 % at start), on the world only: names and the interface are not touched. A slider in the
  panel.
- The sun's and moon's path is tilted 15 degrees toward the south: south walls are lit, north walls in shade, and shadows
  lean, instead of the light running exactly east, overhead, west. A slider in the panel.
- Darker nights outdoors (50 % at start): from dusk the ambient light and the moon's dim, back by morning, while lamps and
  torches keep theirs. A slider in the panel. In the headset the scenery now darkens too (only characters did).
- Path tracing (off at start): every pixel sends random rays each frame for the sun or moon, lamps, the
  sky and bounced light, and NVIDIA's DLSS Ray Reconstruction removes the grain in DLSS's place. A switch in the panel,
  beside ray-traced lighting. It needs an NVIDIA RTX card and `nvngx_dlssd.dll` beside `nvngx_dlss.dll`. It costs most at
  DLAA: `native.rt_traced_dlss = quality` gives it an upscaling mode of its own. In caves and indoor zones that keep the
  game's own light (`native.rt_lamps_indoors`, on at start) the picture stays the ray-traced lighting's. In the headset
  each eye is traced with its own Ray Reconstruction, at the headset's own DLSS mode.
- Spell light: spells, job abilities, weapon skills, and monsters' and pets' moves light what is around them, with
  shadows, in their own colour, while they show. A slider in the panel; with or without path tracing.
- With path tracing, an optional surface shine: scenery mirrors what is around it (`native.rt_traced_shine`, off at start).
  The mirror image shows scenery with its own textures and characters as figures in their own colour.
- Path tracing is a little faster (about 0.4 ms a frame at DLAA and 5120 x 2160 in a crowded town): a shiny surface traces
  its mirror or its bounced light each frame, picked by weight, instead of both; places where the game's own light replaces
  the traced light trace no bounces; a pixel's two lamp picks share one look over the lamps. At Quality and below, the
  depth copy the game's visibility checks read is made again only when it is needed.
- With path tracing, characters stand in the bounced and sky light and tint what is near them, and the sky lights by
  direction: toward the horizon in the hue of the game's haze (`native.rt_traced_sky`).
- DLSS is told where spells, glows and other effects changed the picture each frame, so they follow the frame instead of
  smearing behind moving surfaces (flat play). A switch in the panel's DLSS tab.
- Characters are lit by the sun and moon per pixel instead of per corner, so light flows smoothly across arms, faces and
  gear. A switch in the panel's Sun and moon tab.
- Ground mist (off at start): low-lying mist in the zone's own fog colour, thicker below you and thinning upward, brighter
  toward the sun or moon where their light reaches it, so it lies in shade under trees and roofs. It is worked out with
  the light shafts, so it shows in the headset and under path tracing too, and it needs ray-traced lighting. A slider in
  the panel.
- Light shafts are drawn with path tracing on too (they were left out there).
- The air can follow the game's fog (`native.air_fog`, off at start): light shafts and ground mist thicker on a foggy day,
  thinner on a clear one.
- Sun streaks (`native.rt_streaks`, off at start): the classic "god rays", the bright sky near the sun smeared along lines
  away from it, past roof edges and through branches. In the headset each eye draws its own, toward the sun as that eye
  sees it.
- The painted colours' dial (`native.rt_paint_shade`, 100 % at start; in the panel's Shade tab): how much of the shade the
  game painted into the scenery's corners stays under XIris's own light. Lower takes that share of its darkness out and
  keeps its colour, so a place the game painted dark (the ground under Windurst's houses) is shaded by the real shadows
  instead of twice. The idea is ffxi-linux's.
- With path tracing, the sky lights by direction in the colours of the sky the game draws, by height, for the hour and the
  weather (`native.rt_traced_dome`, on at start). A level floor's light stays as it was.
- Surface shine, with path tracing, goes by the surface (`native.rt_traced_surfaces`, on at start): floors take the dial
  whole, walls a quarter, green ground none, and a dark surface more than a pale one. Before, every surface alike.
- A mirror shows what is in view as the game drew it (`native.rt_traced_screen`, on at start; with surface shine):
  characters with their own textures and gear, and lantern flares and spell glows. Before, a figure in one colour.
- Halos round lamps and torches (`native.rt_halos`, off at start): a soft glow in the air round each lamp, more in
  ground mist; with lamps and torches as our own lights.
- Water mirrors (`native.rt_traced_water`, off at start; with path tracing): water shows the sky, the shore and the
  buildings, more the flatter you look across it. The water itself stays as the game draws it. So far only where a
  zone's scenery holds the game's own water planes (Bastok Markets).
- Material maps (`native.material_maps`, off at start; with our own sun and moon light): relief from Vana Client's
  material pack on the scenery's textures. Stone, sand, wood and brick catch the sun, the moon and, with path tracing,
  lamps, bounced light and mirrors in their grain; with surface shine, smooth patches mirror more than rough ones. The
  pack is not part of XIris: unpack its `index.bin` and `maps` into a `materials` folder beside `d3d8.dll`, or name its
  folder with `native.material_pack`. A slider in the panel's path tracing tab. A pack finds a texture by its picture, so
  a pack made from an HD texture pack's own textures lines up with them. With Vana's pack under an HD texture pack
  (XIPivot), the replaced textures can find the maps of the game's own texture by its name instead: run
  `python -I scripts\material-names.py <game folder> <pack folder>` once to write the pack's names file (in a test with
  NextHD, 85 % of its world and gear textures, none wrong), but those maps were made for the game's own pictures and do
  not line up with the HD ones. The Checks tab shows which textures have maps: green, and red where the pack has none.
- Gear shine as on the PS2 (`native.gear_shine`, off at start; not yet seen working in the game): reflective gear's
  reflection is read from the middle of its picture and added at full strength. The PC game reads the picture's corner
  and adds half, as portfix found.
- Ambient occlusion on characters too: under hats and arms, between the legs. It needs ray-traced lamps and torches on
  (their surface tells it which way each part faces).
- A settings panel for Windower 4: `//xiris`. The same settings and tabs as Ashita's panel, as clickable rows: a click
  switches a setting or raises it, a right-click or the wheel lowers it.
- The glow of avatars, trusts and other glowing characters is scaled to the screen: a smooth ring of the size the game was
  made for instead of a thin blocky edge, each turning copy of the body crisp, and it no longer turns black over shadows.
  Grass in front of them no longer leaves its shape in their glow.
- Heat haze, water shimmer and the distortion of spells and weapon skills are scaled to the screen: what is seen through them
  is as fine as the game made it for 1024 x 768 instead of a blocky smear, flat and in the headset.
- Magic circles that spells and weapon skills paint on the ground are drawn as finely, and as wide as the game made them on
  a 4:3 screen instead of narrower on wide screens.
- Characters, monsters and gear whose models are brighter than others keep that brightness under ray-traced light.
- Glowing characters keep half of the light of their own that the game gives them at night and in shade.
- The settings panel (`/xiris`) holds every setting XIris takes while it runs, in nine tabs: Display, DLSS, Sun and moon,
  Bounce, Shade, Lamps, Path tracing, Effects, and Checks (views for comparing, not remembered). A row is greyed where it
  cannot act: what it needs is off, or path tracing does that part its own way, and a line says why; a row that path
  tracing uses only in part says so. `/xiris <tab>` opens the panel on a tab. The developer add-on is retired; the
  settings it remembered come over to the panel once.
- Eye adaptation and the try-outs for shadows that crawl are gone, and the sun and moon always move smoothly (no more
  2.4-second steps).
- Lamp lights shown as balls (a check) show under path tracing too.
- Papers on walls under a roof (Port Jeuno's airship rooms) keep their colour under path tracing with "No painted sunlight
  under roofs" on; before, the game's daylight copies laid over them counted as their colour and left them faint or
  dark with bright edges.
- "One light a lamp" no longer leaves a lamp dark because the light of another lamp nearby hangs within reach of it
  (the lamps in Port Jeuno's airship arches).
- Back in the panel, from the look add-on before XIris: Shadow strength (Shade tab), Least light in dark places and bounce
  light in caves and indoor zones (Bounce tab), Indoor light under our lamps (Lamps tab), and the game's big far glows
  (Effects tab: the orange light around far houses and towers, hidden at start; held still instead of turning with the
  camera, on at start, when shown). They had kept working at their start values with no row to change them.
- "Lamps light their own lantern" lights a lantern's glass and nothing else: the glass is the lantern's own part nearest
  its flame, and the lamp lights it evenly whichever way it faces, at any lantern's size. The hood or housing beside it
  keeps ordinary light. Before, everything within a unit of the flame took the light, so a lantern's hood glowed as one
  flat patch, and a smaller reach left big lanterns half dark.
- Lamps seen from farther away: the game stops a lamp's flame, glow and crystal within 25 to 55 units of the camera (each
  lamp's generator makes nothing past its own distance, and what it made fades out), and leaves the glass they hang in
  out of the camera's list of what to draw, so Port Jeuno's wall lanterns went dark across a room in plain sight. They
  now stay three times as far (a slider in the Lamps tab, 100 % to 500 %; 100 %: the game's distances). Only zone lamps
  are changed; every other effect keeps the game's distances.
- Path tracing fixes:
  - Papers on walls and dirt on stone keep their colour in shade and under lamps;
    before, path tracing showed the bare surface beneath them outside the sun (Port Jeuno's airship entrances). Lamp
    light without path tracing takes their colour too.
  - Avatars and other brighter or glowing models keep their own brightness and their own light under path tracing
    (Carbuncle was near black at dusk), and lamps light such models as brightly as the game does.
  - A glowing character's ring no longer darkens sunlit ground behind it under path tracing.
  - Dark spell smoke (Fire's) no longer turns into black blobs under path tracing.
- Al'Taieu (the Sea) is lit again: its light is a fixed one from the zone's data, not the sun's path, so it was kept as
  in a cave, and with the game's own light made ours its ground went unlit under the game's colour layers (grey, with a
  red glow round the camera). A fixed light under a sky the game draws is now traced as the zone's sun, with shadows, bounce
  light and path tracing; each area keeps its own light (the sea floor's blue), shadowed by the zone's; the sea's surface
  stays out of the rays, as other water does. Caves keep the game's light as before.
- Trees, bushes, fences and awnings no longer flicker as you move: their shadows faded out over the last 15 % of the
  distance the game draws them at, by a pattern that changed every frame (and in path tracing switched whole at half
  way), so a tree at middle distance flickered on its trunk and its shadow while walking or swaying. They now cast whole
  for as long as the game draws them.
- Contact shading no longer flickers round plants: grass blades and leaves no longer count as something that closes a
  spot in (they sway and are read at a detail that changes with distance, so the shading round them came and went as
  you moved). Walls, rocks, floors and characters still do. Under path tracing too: its least light's
  corners take only the nearest solid thing, so a trunk under its leaves no longer flickers there.
- Under path tracing, whole trees and patches of grass no longer flash to the picture without path tracing as you walk
  (Rolanberry's trees, Port Jeuno's airship dock roof): a leaf is told from a character by its stored distance matching
  the depth, within a thousandth; in some frames whole pieces came out up to a hundredth off, were taken for characters,
  and got a character's light and part of the plain picture. They now match within a fiftieth; the sun and moon pass's
  own leaf test too.
- Under path tracing, leaves no longer go dark and light again as the plant sways or you move (Rolanberry's trees,
  Al'Taieu, Port Jeuno's far canopy): a leaf's own rays toward the sun, moon and lamps started from its depth's point and
  along the light, and with the light near the leaf's plane met the leaf itself. They now start from the leaf's exact
  point, off the leaf on the light's side, as without path tracing.
- Under path tracing, trees, grass and fences take their bounced light from the light meters, as without path tracing
  (about as bright): traced ray by ray among swaying leaves and the sky between them, it was too uneven from one frame to
  the next for the grain remover at lower frame rates. Their sun, moon and lamp light are still traced.
- XIris keeps the game's time itself: the game no longer runs fast above 60 frames a second, or slow between 30 and 60,
  without TrueFPS, FrameFix or the fps add-on. The game counts every frame as at least a whole 60th of a second; XIris
  answers its tick from a high-precision clock instead, in whole 60ths with the rest carried to the next frame, so
  everything keeps its own speed. With TrueFPS or FrameFix loaded first, the game keeps its own timing and XIris's is off
  (the panel says so).
- Smooth motion (always on; the Display tab says how many routines it found): the game's routines that move something by its
  tick are each given the frame's own share of a 60th, so the camera (orbit, follow, recenter, zoom, lock-on, first person,
  walls), your character (running, gravity, stairs), other characters (movement between server updates, facing, fades,
  walking pace), animations and their blends, spell and weapon skill effects, weapon trails, cast and hold bars, cutscene
  moves, cloth in the wind, mounts and the creation preview are smooth above 60 frames a second, and between 30 and 60.
  Counters the game keeps per frame (the target name's pulse, mouse repeat, Help Desk, the network icon, connection retries)
  keep the game's own pace. A cutscene actor a high frame rate leaves short of its mark is helped on after half a second.
  This is TrueFPS's smooth mode (version 1.3, MIT), rebuilt in XIris: found and checked in the game once at start, with
  camera tools such as xicamera left their own values.
- Cutscenes played faster (Display tab, `native.cutscene_speed`, `/look cutscene`, normal at start): 2 to 6 times, the
  whole scene at once, while the server has your character in an event and the game's own event flag is set; at their own
  speed while one of their choice menus is open (answers, items shown, yes and no). In the world only. TrueFPS's (its
  detection credited to Spiken and atom0s's fastcs), rebuilt in XIris: it works under Windower too.
- Cutscene speed-up in real conversations: a talk hands the game's control to the NPC, and XIris read the NPC's status in
  place of your character's. Your character is now the one named before the event, and only ever a player character.
- A long frame (a hitch) is spread over the next four and counted once, as TrueFPS does: before, it was paid back twice, so
  after each hitch the world lagged, rushed ahead and then slowed for a moment. A late frame also starts the frame limit's
  rhythm again instead of being followed by a short one.
- Show frame rate (Display tab, `/xiris fps`, under Windower `//xiris fps`): the frames drawn each second, counted every
  half second, in a small box at the top left that can be dragged. Kept by the panel itself; off at start.
- The game's waits counted in drawn frames kept to the clock while XIris holds the game's time, at any frame rate: the
  connection timeout (two minutes, so a few seconds of server silence at a high frame rate no longer end in FFXI-3001), the
  logout's wait, the camera's collision refresh, the chat caret's blink and the Help Desk's and character naming's menu
  cursors. TrueFPS's, rebuilt in XIris.
- Smooth motion beyond TrueFPS (51 routines in all): a weapon skill's or ability's dash to its target and move to a point;
  the map's opening, zoom and glide; furniture and other model actors turning; characters' head turning. Windows sliding
  into place and the map's fade, which the game moves once a drawn frame (2.75 times as fast at 165 frames a second), now
  take the time they take at 60. Left as the game has them: knockbacks and slides (a whole 60th a step), the map's pan by
  stick or mouse (fixed per-frame distances), the camera's shake, the macro bar's lines (one a frame).
- A frame limit of XIris's own (Display tab, `native.fps_limit`, `/look fps`): none, the screen (with vertical sync its
  refresh; without, a little under it, so G-Sync keeps every frame), or 20 to 1000 frames a second. Behind other windows
  a lower rate can be set (`native.fps_background`, `/look fps background`). Out of the world (the title, character
  select, between zones) the game never runs faster than 60, where it counts its waits for the servers in frames. In the
  headset the screen's rate is the headset's own. The wait is a high-resolution timer and a short spin at the start of the
  frame, on an even cadence. `native.max_fps`, the old test cap, is read as the frame limit when it is the only one.
