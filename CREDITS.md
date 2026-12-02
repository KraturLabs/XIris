# Credits

XIris is by KraturLabs, developed together with Claude, Anthropic's AI model, in Claude Code. It builds on the work of the
people and projects below. "Ported" means XIris contains their code,
or code rebuilt from it: their licences and full notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and the
files are listed in [LICENSING.md](LICENSING.md). "Referenced" means XIris took ideas, findings or values from them and
wrote its own code.

## Ported

| Project | By | What XIris takes | Licence |
|---|---|---|---|
| [d3d8to9](https://github.com/crosire/d3d8to9) | Patrick Mours (crosire) | The DLL's entry points and the `IDirect3D8` object | BSD 2-Clause |
| [Vana Client](https://github.com/lenonk/vana-client) | Lenon Kitchens | Portions of the cloth simulation and its tests, scenery visibility testing, material pack loading and texture matching | MIT |
| [TrueFPS](https://github.com/SQLCommit/TrueFPS) | SQLCommit | Smooth motion at any frame rate, the frame's step, the game's waits and the chat caret kept to the clock, and the cutscene speed-up's detection | MIT |
| [FidelityFX CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS) | AMD | The sharpening's arithmetic | MIT |
| [NVAPI](https://github.com/NVIDIA/nvapi) | NVIDIA | The function IDs and structure layouts for the screen's variable refresh and frame pacing checks | MIT |

Two of the findings XIris uses through TrueFPS are ones TrueFPS credits to others: the signature of the game's frame-limit
setter from atom0s's fps add-on for Ashita (GPL-3.0-or-later), and the cutscene detection from Spiken's and atom0s's fastcs.

## Contributed

| Who | What |
|---|---|
| [AssortedGoods](https://github.com/AssortedGoods) | Cel Shading: the outlines and flat tones, sent as a patch in [issue #4](https://github.com/KraturLabs/XIris/issues/4) |

## Libraries

- **NVIDIA DLSS SDK** (NVIDIA): DLSS Super Resolution and DLAA, DLSS Ray Reconstruction and DLSS Frame Generation, called
  through NVIDIA's NGX. NVIDIA's libraries are in the download under the NVIDIA RTX SDKs License.
- **DirectXMath** (Microsoft, MIT), from the Windows SDK.

## Runs with

[Ashita v4](https://www.ashitaxi.com/) and [Windower 4](https://www.windower.net/): XIris's settings panels are add-ons for
them. None of their code is in XIris.

## Referenced

| Project | By | What XIris referenced | Licence |
|---|---|---|---|
| [VanaCore](https://github.com/CatsAndBoats/VanaCore) | Vekien | Its findings that frame generation's frames shown from the game's own queue reach the screen late and in pairs, and that the game must stay at 60 frames a second outside the world; the darker nights' ratios; the floors' shine rules; the screen streaks | GPL-3.0-or-later |
| [XI on Anything](https://github.com/rubymatrix/xi-on-anything) | Joshua Tyree | The screen streaks, and the lamp halos worked out without rays | MIT |
| [RTX Remix](https://github.com/NVIDIAGameWorks/dxvk-remix) | NVIDIA | Its shadow terminator softening and its values, on the sun-lit scenery | MIT and zlib |

## Published methods

- Randima Fernando, "Percentage-Closer Soft Shadows", 2005: the soft shadow edges.
- Zander Majercik, Jean-Philippe Guertin, Derek Nowrouzezahrai and Morgan McGuire, "Dynamic Diffuse Global Illumination
  with Ray-Traced Irradiance Fields", 2019: reading the bounce light's meters.
- Matt Jen-Yuan Chiang, Yining Karl Li and Brent Burley, "Taming the Shadow Terminator", 2019: the softening RTX Remix
  builds on.
