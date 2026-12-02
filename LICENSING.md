# XIris licensing

XIris
Copyright (C) 2026 KraturLabs

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version, with
the additional permissions below (GNU GPL section 7).

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with this program ([LICENSE](LICENSE); `licenses\XIris.txt`
in a download). If not, see <https://www.gnu.org/licenses/>.

SPDX-License-Identifier: `GPL-3.0-or-later` (with the additional permissions below)

## Additional permissions under GNU GPL version 3 section 7

They apply to every part of XIris that is under the GPL. Whoever conveys a modified version may remove them from their version,
as section 7 allows.

1. **NVIDIA DLSS.** If you modify this Program, or any covered work, by linking or combining it with the NVIDIA DLSS SDK or
   NVIDIA NGX SDK (or a modified version of either), including NVIDIA's NGX library (such as `nvsdk_ngx_s.lib`) and
   NVIDIA's DLSS runtime libraries (such as `nvngx_dlss.dll`, `nvngx_dlssd.dll` and `nvngx_dlssg.dll`), containing parts
   covered by the terms of NVIDIA's licence for them, the licensors of this Program grant you additional
   permission to convey the resulting work. NVIDIA's software stays under NVIDIA's licence: this permission does not put it
   under the GPL, and its source code is not part of the Corresponding Source of such a combination.

2. **AMD FidelityFX (FSR).** If you modify this Program, or any covered work, by linking or combining it with AMD's
   FidelityFX SDK (or a modified version of it), including AMD's signed runtime libraries such as
   `amd_fidelityfx_loader_dx12.dll`, `amd_fidelityfx_upscaler_dx12.dll` and `amd_fidelityfx_framegeneration_dx12.dll`, containing parts covered by the terms of AMD's
   licence for them, the licensors of this Program grant you additional permission to convey the resulting work. AMD's
   software stays under AMD's licence: this permission does not put it under the GPL, and its source code is not part of
   the Corresponding Source of such a combination.

3. **The game, and the programs it runs with.** If you modify this Program, or any covered work, by linking or combining it
   with (a) the FINAL FANTASY XI or PlayOnline client software, (b) a program that starts the game or loads into it, such as
   a bootloader, Ashita or Windower, together with the plugins and addons they load, (c) Microsoft's Direct3D shader
   compiler libraries (`d3dcompiler_47.dll`, `dxcompiler.dll`, `dxil.dll`), or (d) a graphics card's driver and the
   libraries it installs (such as NVIDIA's `nvapi.dll`), where none of these is itself based on the Program
   (each an "Independent Module"), the licensors of this Program grant you additional permission to convey the resulting
   work, with each Independent Module under its own terms, provided that you convey the Program's part under this License.

## What is under which licence

| Path | Licence |
|---|---|
| Everything not listed below | GPL-3.0-or-later with the permissions above, Copyright (C) 2026 KraturLabs |
| `src/d3d8/source/` (the DLL's entry points and `IDirect3D8`) | From d3d8to9 by Patrick Mours, BSD 2-Clause; XIris's changes GPL-3.0-or-later |
| `src/scene/cloth.cpp`, `cloth.hpp`, their cases in `tests/scene-registry-test.cpp`, the bounds test in `src/native/scenery_assets.cpp`, the material pack's reader in `src/native/material_pack.cpp` and `material_maps.cpp` | Ported from Vana Client, MIT, Copyright (c) 2026 Lenon Kitchens; XIris's changes GPL-3.0-or-later |
| `src/native/game_smooth.cpp` | Rebuilt from TrueFPS's smooth mode, MIT, Copyright (c) 2026 SQLCommit; XIris's changes GPL-3.0-or-later |
| `src/native/game_waits.cpp`, and `PacedCountdown` in `game_clock.hpp` | Rebuilt from TrueFPS's waits and caret pacing, MIT, Copyright (c) 2026 SQLCommit; XIris's changes GPL-3.0-or-later |
| `GameStep` in `src/native/game_clock.hpp`, `src/native/game_time.cpp`, and the cutscene patterns in `client_discovery.cpp` | Rebuilt from TrueFPS's frame step and cutscene speed-up, MIT, Copyright (c) 2026 SQLCommit; XIris's changes GPL-3.0-or-later |
| `sharpened` in `src/native/look_passes.cpp` | Follows AMD's FidelityFX CAS, MIT, Copyright (c) 2017-2019 Advanced Micro Devices, Inc.; XIris's changes GPL-3.0-or-later |
| `src/native/screen_vrr.cpp` (NVAPI's function IDs and structure layouts) | From NVAPI's headers, MIT, Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES; the rest GPL-3.0-or-later |
| `third_party/dlss/` | NVIDIA's licence. Not in the repository: `scripts/Get-Dlss.ps1` downloads it |
| `third_party/fidelityfx/` | AMD's licence. Not in the repository: `scripts/Get-Fsr.ps1` downloads it |

The texts of those licences are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `licenses/`; whose work XIris builds on
is in [CREDITS.md](CREDITS.md).

## Source code

XIris's source code, the Corresponding Source of every download, is at <https://github.com/KraturLabs/XIris>.
