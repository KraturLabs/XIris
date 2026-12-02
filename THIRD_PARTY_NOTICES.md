# Third-party notices

XIris contains code from, or follows the code of, the projects below. Their licences apply to that code. The download also
contains NVIDIA's DLSS libraries, under NVIDIA's own licence (the last section). Whose work XIris builds on, and how, is in
[CREDITS.md](CREDITS.md).

## d3d8to9

The DLL's entry points and the `IDirect3D8` object in `src/d3d8` are what is left of d3d8to9
(https://github.com/crosire/d3d8to9, commit `6cdb8a8`).

Copyright (C) 2015 Patrick Mours. All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

  * Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
  * Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Vana Client

https://github.com/lenonk/vana-client, commit `685eb120ad093be1136c36c04806c074d946c431`. The cloth simulation
(`src/scene/cloth.cpp`) and its test cases (`tests/scene-registry-test.cpp`) are ported from its `client/cloth.rs`. The scenery bounds test
(`src/native/scenery_assets.cpp`) follows its `render/cull.rs` and `render/zone.wgsl`. The material maps
(`src/native/material_pack.cpp`, `material_maps.cpp`, and `bend` in `scenery_renderer.cpp`) follow its `material.rs`, `dat/zone.rs`
(`Texture::content_key`), `dat/texmip.rs` and `render/zone.wgsl` (commit `2c7fd37c`), so XIris can read Vana Client's material pack;
the pack itself is not part of XIris.

MIT License

Copyright (c) 2026 Lenon Kitchens

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## TrueFPS

https://github.com/SQLCommit/TrueFPS, version 1.3 (commit `ef24055`). Smooth motion (`src/native/game_smooth.cpp`) rebuilds its
smooth mode for XIris: which of the game's routines read its tick, where they are (its patterns, offsets and constants), how
each is re-timed, and the arithmetic of each (the per-frame values, the stubs' work, the entity, trail, cutscene, counter and
gust clocks). The frame's step (`GameStep` in `src/native/game_clock.hpp`: the last four frames' mean, each at most 20 60ths),
the game's waits counted in frames (`src/native/game_waits.cpp` and `PacedCountdown` in `game_clock.hpp`: the connection
timeout, the logout's wait, the camera's collision refresh, the chat caret and four menu cursors) and the cutscene speed-up's
reading of the game's local event flag and paused menus (`src/native/game_time.cpp` and its patterns in
`src/native/client_discovery.cpp`, which TrueFPS credits to Spiken and atom0s's fastcs) come from it too.

MIT License

Copyright (c) 2026 SQLCommit

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## AMD FidelityFX CAS

https://github.com/GPUOpen-Effects/FidelityFX-CAS, version 1.20190610. The window pass's sharpening (`sharpened` in
`src/native/look_passes.cpp`) follows CAS's arithmetic: the neighbourhood's headroom, its square root, and the peak between
-1/8 and -1/5.

Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## NVAPI

https://github.com/NVIDIA/nvapi, release R620. The screen's variable refresh and frame pacing checks
(`src/native/screen_vrr.cpp`) carry NVAPI's function IDs and the layouts of its structures from `nvapi.h` and
`nvapi_interface.h`, and call the NVIDIA driver's own `nvapi.dll`, which is not in the download.

SPDX-FileCopyrightText: Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
SPDX-License-Identifier: MIT

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.

## DirectXMath

https://github.com/microsoft/DirectXMath, as the Windows SDK has it (not in this repository). Its inline functions are
compiled into `d3d8.dll`.

The MIT License (MIT)

Copyright (c) Microsoft Corporation.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## NVIDIA DLSS

XIris uses the NVIDIA DLSS SDK (https://github.com/NVIDIA/DLSS, version 310.9.16), which is not part of this repository:
`scripts/Get-Dlss.ps1` fetches it. The download contains three of NVIDIA's libraries from it, unmodified and with NVIDIA's
signature: `nvngx_dlss.dll` (DLSS Super Resolution and DLAA), `nvngx_dlssd.dll` (DLSS Ray Reconstruction) and
`nvngx_dlssg.dll` (DLSS Frame Generation). `xiris-helper.exe` contains NVIDIA's NGX library and NGX's helper functions,
through which it calls all three.

Those parts are Copyright (c) NVIDIA Corporation and are licensed to you by NVIDIA under the NVIDIA RTX SDKs License
(`licenses/NVIDIA-RTX-SDKs-License.txt` in the download), not under XIris's licence. Among its terms: they are only for
systems with NVIDIA graphics cards (its supplement, section 1); you may not reverse engineer, decompile or disassemble them,
or remove their notices (section 4a); you may not modify them, or distribute them on their own, apart from XIris (section
4b); you may not get around their technical limits or security (section 4d), or use them in a way that would put them
under an open-source licence (section 4e); NVIDIA gives no warranty for them (sections 10 and 11); and U.S. export law
applies to them (section 15). Whoever passes the download on passes these files on under that licence too.

The notices for third-party software in NVIDIA's DLSS libraries are in `licenses/DLSS-third-party.txt`.

NVIDIA, DLSS, GeForce and RTX are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other
countries. NVIDIA does not sponsor or endorse XIris.

## AMD FidelityFX (FSR)

XIris uses AMD's FidelityFX SDK (https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, v2.4.0), which is not part of this
repository. The download contains AMD's signed `amd_fidelityfx_loader_dx12.dll`, `amd_fidelityfx_upscaler_dx12.dll`,
`amd_fidelityfx_framegeneration_dx12.dll` and `amd_fidelityfx_denoiser_dx12.dll` (FSR Ray Regeneration), and
`xiris-helper.exe` is built with the SDK's API headers. Those parts are Copyright (C) Advanced Micro Devices, Inc. and under AMD's
licence for the SDK (`licenses/AMD-FidelityFX-License.md` in the download), not XIris's licence. AMD and FidelityFX are
trademarks of Advanced Micro Devices, Inc. AMD does not sponsor or endorse XIris.
