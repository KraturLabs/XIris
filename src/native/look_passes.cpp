#include "look_passes.hpp"
#include "xi.hpp"
#include <algorithm>
#include <cstring>
#include <d3dcompiler.h>

namespace xi12::native {
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT kConstants = 12;   // the passes' root constants (cbuffer C)
// One full-screen triangle; constants: source size, target size, mode (0 bilinear, 1 sharp), names present, and a
// colour the result is multiplied by (VR's eyes: the game's screen tint, fades; 1 everywhere else).
constexpr char shader[] = R"(
cbuffer C : register(b0) { float2 src_size; float2 dst_size; float sharp; float names; float sharpen; float layers; float3 tint;
                           float names_moved; };
// Frame generation's names (names_moved of them): each name's window rectangle in the names layer and where a made frame
// moves it (xy).
cbuffer Moved : register(b1) { float4 name_rect[64]; float4 name_shift[64]; };
Texture2D<float4> src : register(t0);
Texture2D<float4> layer : register(t1);
Texture2D<float4> on_black : register(t2);   // frame generation's interface: the window image black under it ...
Texture2D<float4> on_white : register(t3);   // ... and white (times the copy's tint)
SamplerState lin : register(s0);
float4 vs_main(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}
// Catmull-Rom (B = 0, C = 0.5): sharp, interpolating, the usual "sharp" resize kernel.
float cr(float x) { x = abs(x); return x < 1 ? (1.5 * x - 2.5) * x * x + 1 : x < 2 ? ((-0.5 * x + 2.5) * x - 4) * x + 2 : 0; }
float4 resized(float2 pos) {
    if (all(src_size == dst_size)) return src.Load(int3(pos, 0));            // 1:1: an exact copy
    const float2 uv = pos / dst_size;
    if (sharp == 0) return src.SampleLevel(lin, uv, 0);                      // the game's own copy is bilinear
    // Widen the kernel by the ratio when shrinking, so every source pixel is weighed (no aliasing).
    const float2 ratio = max(src_size / dst_size, 1);
    const float2 p = uv * src_size - 0.5, base = floor(p);
    const int2 reach = int2(ceil(2 * ratio));
    float4 sum = 0; float weight = 0;
    [loop] for (int y = 1 - reach.y; y <= reach.y; ++y)
    [loop] for (int x = 1 - reach.x; x <= reach.x; ++x) {
        const float2 t = base + float2(x, y), d = (t - p) / ratio;
        const float w = cr(d.x) * cr(d.y);
        sum += w * src.Load(int3(clamp(t, 0, src_size - 1), 0));
        weight += w;
    }
    return saturate(sum / weight);
}
// Contrast-adaptive sharpening (after AMD's FidelityFX CAS, MIT): the pixel pushed away from its four neighbours by a
// share that shrinks where the neighbourhood is already near black or white, so edges sharpen without clipping halos.
float3 sharpened(int2 p, float3 e) {
    const int2 hi = int2(src_size) - 1;
    const float3 b = saturate(src.Load(int3(clamp(p + int2(0, -1), 0, hi), 0)).rgb), d = saturate(src.Load(int3(clamp(p + int2(-1, 0), 0, hi), 0)).rgb);
    const float3 f = saturate(src.Load(int3(clamp(p + int2(1, 0), 0, hi), 0)).rgb), h = saturate(src.Load(int3(clamp(p + int2(0, 1), 0, hi), 0)).rgb);
    const float3 lo = min(e, min(min(b, d), min(f, h))), top = max(e, max(max(b, d), max(f, h)));
    const float3 w = sqrt(saturate(min(lo, 1 - top) / max(top, 1e-5))) * (-1 / lerp(8.0, 5.0, sharpen));
    return saturate((e + (b + d + f + h) * w) / (1 + 4 * w));
}
// The name a names-layer pixel belongs to: of the names' rectangles that hold it, the one whose centre is nearest (a name
// is laid out around its centre); -1: none.
int owner(float2 q, uint count) {
    int best = -1;
    float nearest = 1e30;
    [loop] for (uint k = 0; k < count; ++k) {
        const float4 r = name_rect[k];
        if (all(q >= r.xy && q < r.zw)) {
            const float2 d = q - 0.5 * (r.xy + r.zw);
            if (dot(d, d) < nearest) { nearest = dot(d, d); best = int(k); }
        }
    }
    return best;
}
float4 ps_window(float4 pos : SV_Position) : SV_Target {
    float4 c = resized(pos.xy);
    if (sharpen > 0 && all(src_size == dst_size)) c.rgb = sharpened(int2(pos.xy), saturate(c.rgb));   // (1:1: DLSS's output)
    if (names != 0) {   // premultiplied names layer over the world, before the game's colour multiply (fades)
        float4 n = 0;
        if (names_moved > 0) {
            // A made frame: each name's pixels from where they were, moved by that name's own step. Names overlap where their
            // characters stand close: a pixel moves only with the name it belongs to (owner), so one name never takes
            // another's step. Pixels of the names pass that belong to no name stay where they are.
            const uint count = uint(names_moved);
            bool found = false;
            [loop] for (uint j = 0; j < count && !found; ++j) {
                const float2 from = pos.xy - name_shift[j].xy;
                const float4 r = name_rect[j];
                if (all(from >= r.xy && from < r.zw && from >= 0 && from < dst_size) && owner(from, count) == int(j)) {
                    const float4 v = layer.Load(int3(from, 0));
                    if (v.a > 0) { n = v; found = true; }
                }
            }
            if (!found && owner(pos.xy, count) < 0) n = layer.Load(int3(pos.xy, 0));
        } else n = layer.Load(int3(pos.xy, 0));
        c = float4(c.rgb * (1 - n.a) + n.rgb, c.a * (1 - n.a) + n.a);
    }
    c.rgb = saturate(c.rgb * tint);
    if (layers != 0) {   // the game's interface over this picture as it went over the real frame's (every blend linear in it)
        const int3 p = int3(pos.xy, 0);
        const float3 b = on_black.Load(p).rgb;
        c.rgb = saturate(b + (on_white.Load(p).rgb - b) * c.rgb);
    }
    return c;
}
// DLSS's effects mask: where the finished world picture (src) differs from the picture before the game's first effect
// (layer), by its largest channel less a step of 8 bits, times the gain (`sharp`).
float ps_mask(float4 pos : SV_Position) : SV_Target {
    const int2 p = int2(pos.xy);
    const float3 d = abs(src.Load(int3(p, 0)).rgb - layer.Load(int3(p, 0)).rgb);
    return saturate((max(d.r, max(d.g, d.b)) - 0.01) * sharp);
}
// Frame generation's interface: the finished frame (src) wherever it differs from the window image the game copied under
// its interface (layer) by more than a step (`sharp`); elsewhere nothing is written and the made frame under it stays.
float4 ps_interface(float4 pos : SV_Position) : SV_Target {
    const int2 p = int2(pos.xy);
    const float4 f = src.Load(int3(p, 0));
    const float3 d = abs(f.rgb - layer.Load(int3(p, 0)).rgb);
    if (max(d.r, max(d.g, d.b)) <= sharp) discard;
    return f;
}
float ps_depth(float4 pos : SV_Position) : SV_Depth {
    const int2 t = min(int2(floor(pos.xy * src_size / dst_size)), int2(src_size) - 1);
    return src.Load(int3(t, 0)).r;
}
)";
}

bool LookPasses::init(Renderer &r) {
    r_ = &r;
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0, 0};
    D3D12_DESCRIPTOR_RANGE sampler{D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER params[4]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants.Num32BitValues = kConstants;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable = {1, &range};
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[2].DescriptorTable = {1, &sampler};
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;   // b1: frame generation's moved names (the window pass)
    params[3].Descriptor = {1, 0};
    params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC desc{4, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> blob, error, vs, ps_window, ps_depth, ps_mask, ps_interface;
    if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) ||
        FAILED(r.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)))) {
        log("native: look passes root signature failed");
        return false;
    }
    auto compile = [&](const char *entry, const char *target, ComPtr<ID3DBlob> &out) {
        error.Reset();
        if (SUCCEEDED(D3DCompile(shader, sizeof shader - 1, "look_passes", nullptr, nullptr, entry, target,
                                 D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &error))) return true;
        log("native: look passes shader %s failed: %s", entry, error ? static_cast<char *>(error->GetBufferPointer()) : "unknown");
        return false;
    };
    if (!compile("vs_main", "vs_5_0", vs) || !compile("ps_window", "ps_5_0", ps_window) || !compile("ps_depth", "ps_5_0", ps_depth) ||
        !compile("ps_mask", "ps_5_0", ps_mask) || !compile("ps_interface", "ps_5_0", ps_interface))
        return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    p.pRootSignature = root_.Get();
    p.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    p.SampleMask = UINT_MAX;
    p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    p.RasterizerState.DepthClipEnable = TRUE;
    p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.SampleDesc.Count = 1;
    p.PS = {ps_window->GetBufferPointer(), ps_window->GetBufferSize()};
    p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    p.NumRenderTargets = 1;
    p.RTVFormats[0] = DXGI_FORMAT_B8G8R8A8_UNORM;   // W is the game's A8R8G8B8
    if (FAILED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&window_pso_)))) { log("native: look window pass failed"); return false; }
    p.PS = {ps_interface->GetBufferPointer(), ps_interface->GetBufferSize()};
    if (FAILED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&interface_pso_)))) log("native: frame generation's interface pass failed; no made frames");
    p.PS = {ps_mask->GetBufferPointer(), ps_mask->GetBufferSize()};
    p.RTVFormats[0] = DXGI_FORMAT_R8_UNORM;
    if (FAILED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&mask_pso_)))) log("native: the effects mask pass failed; DLSS gets none");
    p.PS = {ps_depth->GetBufferPointer(), ps_depth->GetBufferSize()};
    p.BlendState.RenderTarget[0].RenderTargetWriteMask = 0;
    p.NumRenderTargets = 0;
    p.RTVFormats[0] = DXGI_FORMAT_UNKNOWN;
    p.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    p.DepthStencilState.DepthEnable = TRUE;
    p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    if (FAILED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&depth_pso_)))) { log("native: look depth pass failed"); window_pso_.Reset(); return false; }
    return true;
}

void LookPasses::bind(UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE first, D3D12_CPU_DESCRIPTOR_HANDLE second, const float *constants,
                      const D3D12_CPU_DESCRIPTOR_HANDLE *more, const MovedNames *moved) {
    // (b1 always set: the moved names, or zeros nothing reads)
    const UploadAlloc names = r_->upload(moved ? sizeof(MovedNames) : 256, 256);
    if (names.cpu) {
        if (moved) std::memcpy(names.cpu, moved, sizeof(MovedNames));
        else std::memset(names.cpu, 0, 256);
    }
    auto *l = r_->list;
    l->SetGraphicsRootSignature(root_.Get());
    l->SetGraphicsRoot32BitConstants(0, kConstants, constants, 0);
    l->SetGraphicsRootConstantBufferView(3, names.gpu);
    const D3D12_CPU_DESCRIPTOR_HANDLE table[4]{first, second, more ? more[0] : r_->null_srv_2d, more ? more[1] : r_->null_srv_2d};
    l->SetGraphicsRootDescriptorTable(1, r_->gpu_srv_table(table, 4));
    D3D12_SAMPLER_DESC sd{};
    sd.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sd.MaxLOD = D3D12_FLOAT32_MAX;
    l->SetGraphicsRootDescriptorTable(2, r_->gpu_sampler_table(&sd, 1));
    const D3D12_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    const D3D12_RECT scissor{0, 0, LONG(width), LONG(height)};
    l->RSSetViewports(1, &viewport);
    l->RSSetScissorRects(1, &scissor);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

bool LookPasses::mask(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE after,
                      D3D12_CPU_DESCRIPTOR_HANDLE before, float gain) {
    if (!mask_pso_) return false;
    const float c[kConstants]{float(width), float(height), float(width), float(height), gain, 0, 0, 0, 1, 1, 1};
    r_->list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    bind(width, height, after, before, c);
    r_->list->SetPipelineState(mask_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
    return true;
}

bool LookPasses::lay_interface(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE finished,
                           D3D12_CPU_DESCRIPTOR_HANDLE copied, float step) {
    if (!interface_pso_) return false;
    const float c[kConstants]{float(width), float(height), float(width), float(height), step, 0, 0, 0, 1, 1, 1};
    r_->list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    bind(width, height, finished, copied, c);
    r_->list->SetPipelineState(interface_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
    return true;
}

void LookPasses::window(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE world,
                        UINT world_width, UINT world_height, const D3D12_CPU_DESCRIPTOR_HANDLE *names, bool sharp, const float *tint,
                        float sharpen, const D3D12_CPU_DESCRIPTOR_HANDLE *layers, const MovedNames *moved) {
    const bool move = names && moved && moved->count;
    const float c[kConstants]{float(world_width), float(world_height), float(width), float(height), sharp ? 1.f : 0.f, names ? 1.f : 0.f,
                      sharpen, layers ? 1.f : 0.f, tint ? tint[0] : 1.f, tint ? tint[1] : 1.f, tint ? tint[2] : 1.f,
                      move ? float((std::min)(moved->count, MovedNames::kMost)) : 0.f};
    r_->list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    bind(width, height, world, names ? *names : r_->null_srv_2d, c, layers, move ? moved : nullptr);
    r_->list->SetPipelineState(window_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
}

void LookPasses::depth(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE world_depth,
                       UINT world_width, UINT world_height) {
    const float c[kConstants]{float(world_width), float(world_height), float(width), float(height), 0, 0, 0, 0, 1, 1, 1};
    r_->list->OMSetRenderTargets(0, nullptr, FALSE, &target);
    bind(width, height, world_depth, r_->null_srv_2d, c);
    r_->list->SetPipelineState(depth_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
}
}
