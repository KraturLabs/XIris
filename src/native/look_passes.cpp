#include "look_passes.hpp"
#include "xi.hpp"
#include <algorithm>
#include <cstring>
#include <d3dcompiler.h>

namespace xi12::native {
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT kConstants = 28;   // the passes' root constants (cbuffer C)
// One full-screen triangle; constants: source size, target size, mode (0 bilinear, 1 sharp), names present, and a
// colour the result is multiplied by (VR's eyes: the game's screen tint, fades; 1 everywhere else).
constexpr char shader[] = R"(
cbuffer C : register(b0) { float2 src_size; float2 dst_size; float sharp; float names; float sharpen; float layers; float3 tint;
                           float names_moved;
                           float outline; float outline_width; float2 depth_size;      // Cel Shading's outlines (0: none)
                           float outline_detail; float kinds_on; float outline_fade; float cel;   // cel: its flat tones
                           float3 depth_map; float cel_bands;   // the projection's _43, _34, _33 (0: unknown)
                           float made_share; };   // a made frame's share of the way back to the frame before (0: real)
// Frame generation's names (names_moved of them): each name's window rectangle in the names layer and where a made frame
// moves it (xy).
cbuffer Moved : register(b1) { float4 name_rect[64]; float4 name_shift[64]; };
Texture2D<float4> src : register(t0);
Texture2D<float4> layer : register(t1);
Texture2D<float4> on_black : register(t2);   // frame generation's interface: the window image black under it ...
Texture2D<float4> on_white : register(t3);   // ... and white (times the copy's tint)
Texture2D<float> kinds : register(t5);   // the motion pass's kind of each pixel over 255 (1: a character), where kinds_on
Texture2D<float2> motion_picture : register(t6);   // where made_share: each pixel's place last frame minus now
Texture2D<float> world_depth : register(t4);   // Cel Shading: the world's depth (the world picture's size before DLSS)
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
)" R"(   // (two literals, one shader: each under the compiler's limit for one)
// Cel Shading's outlines. The depth buffer's value is linear across the screen on any flat surface, so its second difference
// (a + b - 2c over a pixel and the two either side of it) is zero on floors and walls however steeply they are seen. It is
// measured against 1 - depth (in proportion to 1 / distance), so a break counts by its share of the distance: the same
// line near and far.
// A made frame shows the picture part of the way back to the frame before, and the depth is the real frame's: what lies
// at a made frame's pixel lay this pixel's motion times the share further on (ps_window sets it once a pixel).
static float2 depth_back = 0;
// At the window's size (DLAA, Native AA) the depth is read in whole pixels: an edge then moves less from frame to frame
// with the camera shift. Smaller (upscaling), between its pixels: whole pixels would step unevenly across a flat wall,
// which the fold test sees as a fine grid of folds; a flat surface's depth is linear, so reading between keeps it exact.
float depth_at(float2 pos) {
    const float2 p = pos / dst_size * depth_size - depth_back;
    return all(depth_size == dst_size) ? world_depth.Load(int3(clamp(int2(p), 0, int2(depth_size) - 1), 0))
                                       : world_depth.SampleLevel(lin, p / depth_size, 0);
}
float view_distance(float d) {
    const float q = d * depth_map.y - depth_map.z;
    return depth_map.x != 0 && q != 0 ? abs(depth_map.x / q) : 0;   // (0: the camera is not known this frame)
}
// Cel Shading's flat tones: this pixel's colour brought to one of a few tones. The brightness is first smoothed over the surface
// the pixel lies on (neighbours at another depth, or much lighter or darker, count for little: the next object and a
// texture's hard edges stay out of it), so the tone follows the light and shade and not the texture's grain; that is
// stepped into `cel_bands` tones with a narrow blend between two, and the colour scaled by tone over brightness, which
// keeps its hue and its texture. Below the darkest tone and above the brightest nothing changes (nights stay dark,
// lights stay bright), and the sky keeps its gradients.
float brightness(float3 c) { return dot(saturate(c), float3(0.299, 0.587, 0.114)); }
float3 toned(float2 pos, float3 colour) {
    const float c = depth_at(pos);
    if (c >= 1) return colour;
    const float here = brightness(colour), nearness = max(1 - c, 1e-7), reach = 5.0 * dst_size.y / 1080.0;
    static const float2 ring[8] = { float2(1, 0), float2(0.7071, 0.7071), float2(0, 1), float2(-0.7071, 0.7071),
                                    float2(-1, 0), float2(-0.7071, -0.7071), float2(0, -1), float2(0.7071, -0.7071) };
    float sum = here, weight = 1;
    for (int k = 0; k < 16; ++k) {
        const float2 p = clamp(pos + ring[k & 7] * (k < 8 ? reach : 0.5 * reach), 0.5, dst_size - 0.5);
        const float l = brightness(src.SampleLevel(lin, p / dst_size, 0).rgb);
        const float same = saturate(1 - 8 * abs(depth_at(p) - c) / nearness), apart = (l - here) / 0.1;
        const float w = same / (1 + apart * apart);
        sum += l * w; weight += w;
    }
    const float smooth = sum / weight, bands = max(2.0, round(cel_bands)), t = smooth * bands;
    float tone = smooth;
    if (t > 0.5 && t < bands - 0.5) {
        const float u = t - 0.5, f = floor(u);
        tone = (f + 0.5 + smoothstep(0.42, 0.58, u - f)) / bands;
    }
    return saturate(colour * lerp(1.0, clamp(tone / max(smooth, 1e-3), 0.25, 4.0), cel));
}
// One direction: x, a break in depth with this pixel on its far side (the line lies on the background, around the nearer
// shape); y, a fold in one surface (a ledge, a plate's edge, a crest in the ground).
float2 outline_pair(float c, float a, float b) {
    const float nearest = max(1 - min(c, min(a, b)), 1e-7);
    const float second = abs(a + b - 2 * c), bend = second / nearest;
    const float da = (c - a) / nearest, db = (c - b) / nearest;   // above 0: that side is nearer than this pixel
    float broken = smoothstep(0.06, 0.18, min(bend, max(da, db) * 2));
    // A gap with nearer things on both sides (the sky between two leaves) is no outline: foliage would be all lines.
    broken *= 1 - smoothstep(0.06, 0.18, min(da, db));
    // A fold: the slope changes by a large share of itself, and it is not a break (those have their line already).
    const float turn = second / (abs(a - c) + abs(b - c) + nearest * 4e-4);
    const float fold = max(c, max(a, b)) < 1 ? smoothstep(0.5, 0.8, turn) * (1 - smoothstep(0.02, 0.06, bend)) : 0;
    return float2(broken, fold);
}
// The same break seen from its near side: this pixel on the nearer shape, at its very edge. The line reaches this far into
// the shape, over the edge's own blended pixels (the smoothed edge and the sharpening's light fringe lie on the shape's
// side of the depth's edge, and showed as a gap between a shape and its line on a light ground). A shape only a few
// pixels wide, with farther things on both sides, is left as it is: a blade or a leaf would be all line.
float outline_inner(float c, float a, float b) {
    const float nearest = max(1 - min(c, min(a, b)), 1e-7);
    const float bend = abs(a + b - 2 * c) / nearest, da = (a - c) / nearest, db = (b - c) / nearest;   // above 0: farther
    return smoothstep(0.06, 0.18, min(bend, max(da, db) * 2)) * (1 - smoothstep(0.06, 0.18, min(da, db)));
}
// The motion pass's kind at a window position (MotionKind: 1 a character, 3 a plant swaying in the wind), where kinds_on.
float kind_at(float2 pos) { return kinds.Load(int3(clamp(int2(pos / dst_size * depth_size - depth_back), 0, int2(depth_size) - 1), 0)) * 255; }
float3 outlined(float2 pos, float3 colour) {
    // The strength is the line's weight: at 1 a bold black line of the full width, lower a finer and lighter one (never
    // a wide grey band, which reads as a blur on a pale ground).
    const float reach = max(1.0, outline_width * (dst_size.y / 1080.0) * (0.4 + 0.6 * outline));
    // The fold lines keep one fine width whatever the outline's: over a longer reach the facets of a rounded model (a
    // face, a chest) add up to a fold and are lined.
    const float fine = max(1.0, 0.7 * dst_size.y / 1080.0);
    const float c = depth_at(pos);
    static const float2 dirs[4] = { float2(1, 0), float2(0, 1), float2(0.7071, 0.7071), float2(0.7071, -0.7071) };
    float broken = 0, fold = 0, nearest = c;
    // A plant's leaves and blades are lined against the ground and the sky, not against each other: every gap in a tree's
    // crown is a break in depth, and lined it fills the tree with black. No fold lines on them either.
    const bool plant = kinds_on > 0 && abs(kind_at(pos) - 3) < 0.5;
    for (int i = 0; i < 4; ++i) {
        const float2 s = dirs[i];
        // The line's weight follows the gap it marks, as a drawing's does: looked for at the full reach first, then drawn
        // at a share of it by how far behind the nearer shape this pixel lies (the gap: 1 - near distance / far distance).
        // A figure against a far hillside or the sky keeps the full width; a fold of the ground against the ground just
        // behind it, or a foot against the floor it stands on, gets a fine line. Far lines narrow as well as lighten.
        const float a = depth_at(pos + s * reach), b = depth_at(pos - s * reach);
        const float near_side = min(c, min(a, b));
        nearest = min(nearest, near_side);
        float weight = lerp(0.35, 1.0, smoothstep(0.3, 0.9, (c - near_side) / max(1 - near_side, 1e-7)));
        // A character's outline keeps the full width whatever lies behind it: seen from above, a figure has only the
        // ground a little behind it all round, and by the gap alone its line would be finer than a rock's.
        bool over_plant = false;   // (this pixel a plant, the nearer shape another)
        if (kinds_on > 0 && near_side < c) {
            const float kind = kind_at(a < b ? pos + s * reach : pos - s * reach);
            if (abs(kind - 1) < 0.5) weight = 1;
            over_plant = plant && abs(kind - 3) < 0.5;
        }
        const float away = view_distance(near_side);
        if (outline_fade > 0 && away > outline_fade) weight *= max(0.35, outline_fade / away);
        const float r = max(1.0, reach * weight);
        // Two reaches a pixel apart: the line's outer edge fades over that pixel.
        const float a1 = depth_at(pos + s * r), b1 = depth_at(pos - s * r);
        const float a2 = depth_at(pos + s * (r + 1)), b2 = depth_at(pos - s * (r + 1));
        if (!over_plant) broken = max(broken, 0.5 * (outline_pair(c, a1, b1).x + outline_pair(c, a2, b2).x));
        const float fa = depth_at(pos + s * fine), fb = depth_at(pos - s * fine);
        if (outline_detail > 0 && !plant) fold = max(fold, outline_pair(c, fa, fb).y);
        if (!plant || abs(kind_at(fa > fb ? pos + s * fine : pos - s * fine) - 3) >= 0.5) broken = max(broken, outline_inner(c, fa, fb));
    }
    float ink = max(broken, fold * outline_detail) * (1 - (1 - outline) * (1 - outline));
    // Far lines thin out, as a drawing leaves the leaves of a distant tree unlined.
    const float distance = view_distance(nearest);
    if (outline_fade > 0 && distance > outline_fade) ink *= outline_fade / distance;
    return colour * (1 - ink);
}
float4 ps_window(float4 pos : SV_Position) : SV_Target {
    float4 c = resized(pos.xy);
    if (sharpen > 0 && all(src_size == dst_size)) c.rgb = sharpened(int2(pos.xy), saturate(c.rgb));   // (1:1: DLSS's output)
    if (made_share > 0) {
        // The motion where this pixel's own leads: beside a character the camera turns with, the world's motion leads onto
        // the character, whose own (none) then keeps the world's depth read where it is, not on the character's.
        const float2 at = pos.xy / dst_size * depth_size;
        const float2 first = motion_picture.Load(int3(clamp(int2(at), 0, int2(depth_size) - 1), 0));
        depth_back = made_share * motion_picture.Load(int3(clamp(int2(at - made_share * first), 0, int2(depth_size) - 1), 0));
        if (all(depth_size == dst_size)) depth_back = round(depth_back);   // (whole pixels where read whole: all alike)
    }
    if (cel > 0) c.rgb = toned(pos.xy, c.rgb);
    if (outline > 0) c.rgb = outlined(pos.xy, c.rgb);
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
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 7, 0, 0, 0};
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
                      const D3D12_CPU_DESCRIPTOR_HANDLE *more, const MovedNames *moved, const D3D12_CPU_DESCRIPTOR_HANDLE *depth,
                      const D3D12_CPU_DESCRIPTOR_HANDLE *kind, const D3D12_CPU_DESCRIPTOR_HANDLE *motion) {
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
    const D3D12_CPU_DESCRIPTOR_HANDLE table[7]{first, second, more ? more[0] : r_->null_srv_2d, more ? more[1] : r_->null_srv_2d,
                                               depth ? *depth : r_->null_srv_2d, kind ? *kind : r_->null_srv_2d,
                                               motion ? *motion : r_->null_srv_2d};
    l->SetGraphicsRootDescriptorTable(1, r_->gpu_srv_table(table, 7));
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
                        float sharpen, const D3D12_CPU_DESCRIPTOR_HANDLE *layers, const MovedNames *moved, const Outline *outline) {
    const bool move = names && moved && moved->count;
    const float c[kConstants]{float(world_width), float(world_height), float(width), float(height), sharp ? 1.f : 0.f, names ? 1.f : 0.f,
                      sharpen, layers ? 1.f : 0.f, tint ? tint[0] : 1.f, tint ? tint[1] : 1.f, tint ? tint[2] : 1.f,
                      move ? float((std::min)(moved->count, MovedNames::kMost)) : 0.f,
                      outline ? outline->strength : 0.f, outline ? outline->width : 0.f, outline ? float(outline->depth_width) : 1.f,
                      outline ? float(outline->depth_height) : 1.f,
                      outline ? outline->detail : 0.f, outline && outline->has_kind ? 1.f : 0.f, outline ? outline->fade : 0.f,
                      outline ? outline->cel : 0.f,
                      outline ? outline->depth_map[0] : 0.f, outline ? outline->depth_map[1] : 0.f, outline ? outline->depth_map[2] : 0.f,
                      outline ? outline->cel_bands : 0.f, outline ? outline->share : 0.f};
    r_->list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    bind(width, height, world, names ? *names : r_->null_srv_2d, c, layers, move ? moved : nullptr, outline ? &outline->depth : nullptr,
         outline && outline->has_kind ? &outline->kind : nullptr, outline && outline->share > 0 ? &outline->motion : nullptr);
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
