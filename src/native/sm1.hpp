// xi12::sm1 - Direct3D 8 shader bytecode (vs_1_0/vs_1_1, ps_1_0..ps_1_4) to HLSL for D3DCompile vs_5_0/ps_5_0.
//
// The generated code assumes the shared HLSL contract from docs/HOW-IT-WORKS.md has been prepended by the caller
// (VSOut, cbuffer VSC { float4 c[96]; }, cbuffer PSC { float4 pc[8]; }, tex2dN / texcubeN / sampN).
// Translators never throw; failures come back as Result::ok == false with a reason in Result::error.
#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
namespace xi12::sm1 {
struct Result {
    bool ok = false;
    std::string hlsl;        // code only; the caller prepends the contract header (VSOut, VSC, PSC, textures)
    std::string error;       // on failure: what wasn't supported (opcode, register, modifier), with token offset
    uint32_t inputs = 0;     // vs: bit N = input register vN read; ps: unused
    uint32_t textures = 0;   // ps: bit N = texture stage N sampled (tex/texbem...); vs: unused
    int max_const = -1;      // highest constant register read (vs c#, ps c#); relative addressing => 95 for vs
    bool uses_a0 = false;    // vs relative addressing
    uint32_t version = 0;    // the version token
};
Result translate_vs(const DWORD *tokens);                       // emits `struct VSIn {...}; VSOut vs_body(VSIn v) {...}`
Result translate_ps(const DWORD *tokens, uint32_t cube_mask);   // emits `float4 ps_body(VSOut i) {...}`; bit N of cube_mask = stage N is a cube texture
size_t token_length(const DWORD *tokens);                       // DWORD count incl. the end token 0x0000FFFF
}
