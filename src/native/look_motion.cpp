#include "look_motion.hpp"
#include "xi.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xi12::native {
namespace {
using Microsoft::WRL::ComPtr;
using namespace DirectX;
constexpr unsigned stride = 1 + MotionStats::measures + MotionStats::measures * MotionStats::bins;   // per kind and class
constexpr unsigned totals_count = MotionKinds * MotionStats::classes * stride + 1;   // and the pixels left out at the edge
constexpr char shader[] = R"(
cbuffer Frame : register(b0) {
    float4 size;          // real width, height, 1/width, 1/height of the world picture
    float4 projection;    // P._11, P._22, P._31, P._32 of this frame
    float4 depth_map;     // P._43, P._34*P._33, P._34, fresh
    row_major float4x4 relative;              // this frame's view space to last frame's
    row_major float4x4 previous_projection;
    float4 view;          // check view, motion made, previous picture kept, one step of the world depth
    float4 jitter;        // Stage 3: this frame's camera shift (xy), the kept previous picture's (zw); real pixels, y down
};
cbuffer Draw : register(b1) { row_major float4x4 to_clip; row_major float4x4 previous_to_clip; float4 draw; };   // kind/255, bias, cut-out
Texture2D cutout : register(t5);        // a cut-out surface's base texture
SamplerState cut_sampler : register(s1);
Texture2D<float> depth : register(t0);
Texture2D<float2> motion : register(t1);
Texture2D<float> kind : register(t2);
Texture2D<float4> world : register(t3);
Texture2D<float4> previous : register(t4);
SamplerState lin : register(s0);

// The distance along the view (clip w) of a depth: d = P._34*P._33 + P._43 / w.
float view_w(float d) { return depth_map.x / (d - depth_map.y); }
float4 vs_full(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}
// Every draw is moved half a real pixel (the game's pixel centres) and by the frame's camera shift, so pixel (i, j)
// shows the point at (i, j) - jitter.xy, unshifted.
float2 ndc_of(float2 at) { return float2(2 * at.x * size.z - 1, 1 - 2 * at.y * size.w); }
// The motion the camera alone gives the surface at an unshifted point: rebuilt in this frame's view space from its
// depth, moved into last frame's view space and projected with last frame's projection. The sky (depth 1) is a direction.
float2 camera_motion(float2 at, float d) {
    const float2 ndc = ndc_of(at);
    const float s = depth_map.z;
    float4 p;
    if (d < 1) {
        const float w = view_w(d), z = s * w;
        p = float4((ndc.x * w - z * projection.z) / projection.x, (ndc.y * w - z * projection.w) / projection.y, z, 1);
    } else p = float4((ndc.x - s * projection.z) / projection.x, (ndc.y - s * projection.w) / projection.y, s, 0);
    const float4 c = mul(mul(p, relative), previous_projection);
    return c.w <= 0 ? float2(0, 0) : (c.xy / c.w - ndc) * float2(0.5, -0.5) * size.xy;
}
struct Out { float2 motion : SV_Target0; float kind : SV_Target1; float depth : SV_Target2; };
Out ps_camera(float4 pos : SV_Position) {
    const int2 px = int2(pos.xy);
    const float d = depth.Load(int3(px, 0));
    Out o;
    o.motion = depth_map.w != 0 ? float2(0, 0) : camera_motion(float2(px) - jitter.xy, d);
    o.kind = 0;
    o.depth = d;   // the depth DLSS is given: the world depth as stored
    return o;
}
struct Replay { float4 pos : SV_Position; float4 now : NOW; float4 before : BEFORE; float2 uv : TEXCOORD0; float alpha : ALPHA; };
Replay vs_replay(float3 p : POSITION, float3 q : PREVIOUS, float4 colour : COLOR, float2 uv : TEXCOORD) {
    Replay o;
    o.uv = uv; o.alpha = colour.a;   // a surface without attributes reads zeros (only cut-outs use them)
    o.now = mul(float4(p, 1), to_clip);
    o.before = mul(float4(q, 1), previous_to_clip);
    o.pos = o.now;
    // The half-pixel shift and the frame's camera shift every world draw gets: the same pixels as drawn, so the depth
    // test below reads the surface the picture shows. now and before stay unshifted: the motion is unshifted.
    o.pos.xy += float2(size.z, -size.w) * (1 + 2 * jitter.xy) * o.now.w;
    return o;
}
struct Moved { float2 motion : SV_Target0; float kind : SV_Target1; };
Moved ps_replay(Replay v) {
    // A cut-out surface covers only what its draw covered: the scenery shader's own rule (scenery_renderer.cpp ps_main).
    if (draw.z > 0.5) {
        const float texel = draw.z > 1.5 ? 1 : cutout.Sample(cut_sampler, v.uv).a;
        clip(floor(saturate(4 * texel * v.alpha) * 255 + .5) - 96.5);
    }
    // Only where this surface is the one the world picture shows: the stored depth, less the draw's bias (steps toward
    // the camera), at this surface's distance, within a small share, three depth steps there and the surface's slope.
    const float w = v.now.w;
    const float tolerance = max(0.002, 0.0005 * w) + 3 * w * w * view.w / abs(depth_map.x) + 0.5 * fwidth(w);
    const float d = depth.Load(int3(v.pos.xy, 0));
    if (d >= 1 || v.before.w <= 0 || abs(view_w(d + draw.y * view.w) - w) > tolerance) discard;
    Moved o;
    o.kind = draw.x;
    o.motion = (v.before.xy / v.before.w - v.now.xy / v.now.w) * float2(0.5, -0.5) * size.xy;
    return o;
}
// Where last frame's picture showed the point this pixel shows, before any motion: the camera shifts differ.
float2 still_at(float2 centre) { return centre + jitter.zw - jitter.xy; }
// A place outside last frame's picture has no history (the camera shift's edge): left out, not clamped.
bool outside(float2 at) { return any(at < 0.5) || any(at > size.xy - 0.5); }
// Last frame's picture at a position in pixels, re-sampled with Catmull-Rom: sharp, and exact when the position falls
// on a pixel centre, so the error of a sub-pixel motion is not inflated by a bilinear blur of fine detail.
float3 previous_at(float2 pos) {
    const float2 p = pos - 0.5, b = floor(p), t = p - b;
    const float2 w[4] = { t * (-0.5 + t * (1 - 0.5 * t)), 1 + t * t * (-2.5 + 1.5 * t), t * (0.5 + t * (2 - 1.5 * t)), t * t * (-0.5 + 0.5 * t) };
    const int2 last = int2(size.xy) - 1;
    float3 s = 0;
    [unroll] for (int y = 0; y < 4; ++y)
        [unroll] for (int x = 0; x < 4; ++x)
            s += w[x].x * w[y].y * previous.Load(int3(clamp(int2(b) + int2(x - 1, y - 1), int2(0, 0), last), 0)).rgb;
    return saturate(s);
}
float3 hue(float h) { return saturate(abs(frac(h + float3(0, 2, 1) / 3) * 6 - 3) - 1); }
float4 ps_view(float4 pos : SV_Position) : SV_Target {
    const int2 px = int2(pos.xy);
    const float3 c = world.Load(int3(px, 0)).rgb;
    const float3 grey = dot(c, float3(0.299, 0.587, 0.114)) * 0.3;
    const uint mode = uint(view.x);
    if (mode == 3) {   // depth (what DLSS is given): near white, far dark; the sky dark blue
        const float d = depth.Load(int3(px, 0));
        if (d >= 1) return float4(0.04, 0.06, 0.18, 1);
        const float t = saturate(log2(max(view_w(d), 0.5) / 0.5) / log2(4000.0));
        return float4((1 - t).xxx, 1);
    }
    if (view.y == 0) return float4(grey, 1);   // no motion picture this frame
    const float2 m = motion.Load(int3(px, 0));
    if (mode == 1) {   // motion: the colour is the direction, the strength the speed (24 pixels a frame and more: full)
        const float len = length(m);
        return float4(lerp(grey, hue(atan2(m.y, m.x) / 6.2831853 + 0.5), len > 0 ? saturate(sqrt(len / 24)) : 0), 1);
    }
    if (mode == 4) {   // kind: camera only grey, characters orange, moving scenery cyan, wind green
        const uint k = min(uint(kind.Load(int3(px, 0)) * 255 + 0.5), 3);
        const float3 colours[4] = { grey, float3(1, .55, .1), float3(.1, .8, 1), float3(.3, 1, .3) };
        return float4(lerp(grey, colours[k], k ? 0.75 : 0), 1);
    }
    // error: how far this frame's colour is from last frame's at the place the motion says the pixel came from
    if (view.z == 0) return float4(grey * float3(1, .6, 1), 1);   // no picture of last frame yet
    const float2 still = still_at(pos.xy);
    if (outside(still)) return float4(grey, 1);   // no history here: the camera shift's edge
    const float3 e = abs(c - previous_at(still + m));
    return float4(lerp(grey, float3(1, .15, .05), saturate(max(e.r, max(e.g, e.b)) * 4)), 1);
}
#define BINS 64
#define MEASURES 4
#define CLASSES 5
#define STRIDE (1 + MEASURES + MEASURES * BINS)
#define BUCKETS (4 * CLASSES)
RWByteAddressBuffer totals : register(u0);
groupshared uint local_totals[BUCKETS * STRIDE];
groupshared uint local_skipped;
uint error_bin(uint steps) { return steps < 32 ? steps : min(32 + (steps - 32) / 7, BINS - 1); }
[numthreads(16, 16, 1)]
void cs_stats(uint3 id : SV_DispatchThreadID, uint gi : SV_GroupIndex) {
    for (uint i = gi; i < BUCKETS * STRIDE; i += 256) local_totals[i] = 0;
    if (gi == 0) local_skipped = 0;
    GroupMemoryBarrierWithGroupSync();
    const int2 px = int2(id.xy) * 2;   // every other pixel each way
    const float2 still = still_at(float2(px) + 0.5);   // with the shift off: the pixel centre itself
    if (px.x < int(size.x) && px.y < int(size.y) && outside(still)) InterlockedAdd(local_skipped, 1);
    else if (px.x < int(size.x) && px.y < int(size.y)) {
        const uint k = min(uint(kind.Load(int3(px, 0)) * 255 + 0.5), 3);
        const float3 c = world.Load(int3(px, 0)).rgb;
        const float2 m = motion.Load(int3(px, 0));
        // The camera's motion as the 16-bit motion picture would hold it, so storage rounding is not counted as motion.
        const float2 cam = f16tof32(f32tof16(camera_motion(float2(px) - jitter.xy, depth.Load(int3(px, 0)))));
        // The pixel's own motion (ours less the camera's), beyond what 16 bits can resolve: its class. Camera-only pixels
        // have none by definition.
        const float own = k ? max(0, length(m - cam) - exp2(-10) * max(length(m), length(cam))) : 0;
        const uint cls = own < 0.05 ? 0 : own < 0.25 ? 1 : own < 0.5 ? 2 : own < 1 ? 3 : 4;
        // Last frame's colour where our motion, the camera's motion alone, no motion, and our motion with its own part
        // reversed say this pixel came from. Without a camera shift `still` is the pixel centre, where the re-sample is
        // the exact pixel.
        const float3 at[MEASURES] = { previous_at(still + m), previous_at(still + cam), previous_at(still),
                                      previous_at(still + 2 * cam - m) };
        const uint base = (k * CLASSES + cls) * STRIDE;
        InterlockedAdd(local_totals[base], 1);
        [unroll] for (uint n = 0; n < MEASURES; ++n) {
            const float3 e = abs(c - at[n]);
            const uint steps = uint(max(e.r, max(e.g, e.b)) * 255 + 0.5);   // 8-bit steps
            InterlockedAdd(local_totals[base + 1 + n], steps);
            InterlockedAdd(local_totals[base + 1 + MEASURES + n * BINS + error_bin(steps)], 1);
        }
    }
    GroupMemoryBarrierWithGroupSync();
    for (uint j = gi; j < BUCKETS * STRIDE; j += 256) if (local_totals[j]) totals.InterlockedAdd(j * 4, local_totals[j]);
    if (gi == 0 && local_skipped) totals.InterlockedAdd(BUCKETS * STRIDE * 4, local_skipped);
}
)";

bool buffer(ID3D12Device *dev, UINT64 bytes, D3D12_HEAP_TYPE heap_type, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
            ComPtr<ID3D12Resource> &out) {
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = heap_type;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
    d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = flags;
    return SUCCEEDED(dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
}
struct DrawConstants { XMFLOAT4X4 clip, previous_clip; float draw[4]; };
bool same_constants(const MotionDraw &a, const MotionDraw &b) {
    return a.kind == b.kind && a.bias == b.bias && a.cut == b.cut && !memcmp(&a.world, &b.world, sizeof a.world) &&
           !memcmp(&a.previous_world, &b.previous_world, sizeof a.world);
}
}

MotionSink::Shown &MotionSink::piece(uint64_t key, uint64_t generation, const void *asset, unsigned pose, const XMFLOAT4X4 &world) {
    Shown &s = shown[key];
    if (s.frame != frame) {
        s.before = s.frame + 1 == frame && s.generation == generation;
        s.before_asset = s.asset; s.before_pose = s.pose; s.before_world = s.world;
        s.generation = generation; s.frame = frame; s.asset = asset; s.pose = pose; s.world = world;
    }
    return s;
}
void MotionSink::moving(const XMFLOAT4X4 &now) {
    if (moving_frame == frame) return;
    moving_ready = moving_frame + 1 == frame;
    moving_still = moving_ready && !memcmp(&now, &moving_now, sizeof now);   // at rest: a piece's world is exactly its last
    if (moving_ready && !moving_still) XMStoreFloat4x4(&moving_step, XMMatrixInverse(nullptr, XMLoadFloat4x4(&now)) * XMLoadFloat4x4(&moving_now));
    moving_travel = moving_ready ? std::sqrt((now._41 - moving_now._41) * (now._41 - moving_now._41) +
        (now._42 - moving_now._42) * (now._42 - moving_now._42) + (now._43 - moving_now._43) * (now._43 - moving_now._43)) : 0.f;
    moving_now = now; moving_frame = frame;
}
void MotionSink::forget(const void *owner) {
    draws.erase(std::remove_if(draws.begin(), draws.end(), [&](const MotionDraw &d) { return d.owner == owner; }), draws.end());
}
void MotionSink::begin(uint64_t f) {
    frame = f; draws.clear();
    bodies = bodies_moved = bodies_unseen = bodies_cpu = 0;
    if (f % 600 == 0)   // pieces not shown for a while hold nothing a later frame can use
        for (auto i = shown.begin(); i != shown.end();) i = i->second.frame + 2 < f ? shown.erase(i) : std::next(i);
}

bool LookMotion::init(Renderer &r) {
    r_ = &r;
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 0, 0, 0};
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_DESCRIPTOR_RANGE cut_range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 5, 0, 0};
    D3D12_DESCRIPTOR_RANGE cut_sampler_range{D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 1, 0, 0};
    D3D12_ROOT_PARAMETER params[5]{};
    params[0].ParameterType = params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[1].Descriptor.ShaderRegister = 1;
    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[2].DescriptorTable = {1, &range};
    params[3].ParameterType = params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[3].DescriptorTable = {1, &cut_range};
    params[4].DescriptorTable = {1, &cut_sampler_range};
    params[3].ShaderVisibility = params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    ComPtr<ID3DBlob> blob, error;
    auto root = [&](const D3D12_ROOT_SIGNATURE_DESC &desc, ComPtr<ID3D12RootSignature> &out) {
        blob.Reset(); error.Reset();
        return SUCCEEDED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) &&
               SUCCEEDED(r.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&out)));
    };
    const D3D12_ROOT_SIGNATURE_DESC graphics{5, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    D3D12_ROOT_PARAMETER compute_params[3]{params[0], params[2], {}};
    compute_params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    const D3D12_ROOT_SIGNATURE_DESC compute{3, compute_params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    if (!root(graphics, root_) || !root(compute, stats_root_)) { log("native: motion root signatures failed"); return false; }
    ComPtr<ID3DBlob> vs_full, ps_camera, vs_replay, ps_replay, ps_view, cs_stats;
    auto compile = [&](const char *entry, const char *target, ComPtr<ID3DBlob> &out) {
        error.Reset();
        if (SUCCEEDED(D3DCompile(shader, sizeof shader - 1, "look_motion", nullptr, nullptr, entry, target,
                                 D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &error))) return true;
        log("native: motion shader %s failed: %s", entry, error ? static_cast<char *>(error->GetBufferPointer()) : "unknown");
        return false;
    };
    if (!compile("vs_full", "vs_5_0", vs_full) || !compile("ps_camera", "ps_5_0", ps_camera) ||
        !compile("vs_replay", "vs_5_0", vs_replay) || !compile("ps_replay", "ps_5_0", ps_replay) ||
        !compile("ps_view", "ps_5_0", ps_view) || !compile("cs_stats", "cs_5_0", cs_stats)) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    p.pRootSignature = root_.Get();
    p.VS = {vs_full->GetBufferPointer(), vs_full->GetBufferSize()};
    p.PS = {ps_camera->GetBufferPointer(), ps_camera->GetBufferSize()};
    p.SampleMask = UINT_MAX;
    p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;   // back faces lie behind the visible surface and fail its test
    p.RasterizerState.DepthClipEnable = TRUE;
    p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.SampleDesc.Count = 1;
    p.NumRenderTargets = 3;
    p.RTVFormats[0] = DXGI_FORMAT_R16G16_FLOAT;
    p.RTVFormats[1] = DXGI_FORMAT_R8_UNORM;
    p.RTVFormats[2] = DXGI_FORMAT_R32_FLOAT;
    for (unsigned i = 0; i < 3; ++i) p.BlendState.RenderTarget[i].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    p.BlendState.IndependentBlendEnable = TRUE;
    bool ok = SUCCEEDED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&camera_pso_)));
    // Positions now and before; a cut-out's vertex colour and texture coordinates from the scenery attribute stream
    // (the scenery pipeline's own offsets, scenery_renderer.cpp SceneryRenderer::state).
    const D3D12_INPUT_ELEMENT_DESC layout[4]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"PREVIOUS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 2, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 2, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
    p.VS = {vs_replay->GetBufferPointer(), vs_replay->GetBufferSize()};
    p.PS = {ps_replay->GetBufferPointer(), ps_replay->GetBufferSize()};
    p.InputLayout = {layout, 4};
    p.BlendState.RenderTarget[2].RenderTargetWriteMask = 0;   // the depth copy stays the camera pass's
    ok = ok && SUCCEEDED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&replay_pso_)));
    p.VS = {vs_full->GetBufferPointer(), vs_full->GetBufferSize()};
    p.PS = {ps_view->GetBufferPointer(), ps_view->GetBufferSize()};
    p.InputLayout = {};
    p.NumRenderTargets = 1;
    p.RTVFormats[0] = DXGI_FORMAT_B8G8R8A8_UNORM;
    p.RTVFormats[1] = p.RTVFormats[2] = DXGI_FORMAT_UNKNOWN;
    p.BlendState.IndependentBlendEnable = FALSE;
    ok = ok && SUCCEEDED(r.dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&view_pso_)));
    D3D12_COMPUTE_PIPELINE_STATE_DESC c{};
    c.pRootSignature = stats_root_.Get();
    c.CS = {cs_stats->GetBufferPointer(), cs_stats->GetBufferSize()};
    ok = ok && SUCCEEDED(r.dev->CreateComputePipelineState(&c, IID_PPV_ARGS(&stats_pso_)));
    if (!ok) { log("native: motion passes could not be built"); shutdown(); return false; }
    return true;
}

void LookMotion::shutdown() {
    if (!r_) return;
    release();
    const auto later = [&](auto &object) { if (object) r_->release_later(object.Detach()); };
    later(camera_pso_); later(replay_pso_); later(view_pso_); later(stats_pso_); later(root_); later(stats_root_);
}
void LookMotion::release() {
    if (!r_) return;
    drop(motion_); drop(kind_); drop(depth_); drop(view_); drop(kept_picture_); kept_ = false;
    if (totals_) r_->release_later(totals_.Detach());
    for (auto &p : pending_) r_->release_later(p.readback.Detach());
    for (auto &s : spare_readbacks_) r_->release_later(s.Detach());
    pending_.clear(); spare_readbacks_.clear(); totals_state_ = D3D12_RESOURCE_STATE_COMMON;
}

bool LookMotion::make(Picture &p, UINT w, UINT h, DXGI_FORMAT format, DXGI_FORMAT srv_format, bool target) {
    drop(p);
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
    d.Format = format; d.SampleDesc.Count = 1;
    d.Flags = target ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE;
    D3D12_CLEAR_VALUE clear{}; clear.Format = format;
    p.state = target ? D3D12_RESOURCE_STATE_RENDER_TARGET : D3D12_RESOURCE_STATE_COPY_DEST;
    if (FAILED(r_->dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, p.state, target ? &clear : nullptr, IID_PPV_ARGS(&p.res)))) {
        log("native: motion picture %ux%u (format %d) could not be made", w, h, int(format));
        return false;
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC s{};
    s.Format = srv_format; s.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    s.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; s.Texture2D.MipLevels = 1;
    p.srv = r_->srv_cpu.alloc();
    r_->dev->CreateShaderResourceView(p.res.Get(), &s, r_->srv_cpu.at(p.srv));
    if (target) { p.rtv = r_->rtv_cpu.alloc(); r_->dev->CreateRenderTargetView(p.res.Get(), nullptr, r_->rtv_cpu.at(p.rtv)); }
    p.width = w; p.height = h; p.format = format;
    return true;
}
void LookMotion::drop(Picture &p) {
    if (p.res) r_->release_later(p.res.Detach());
    if (p.srv != UINT_MAX) r_->srv_cpu.release(p.srv);
    if (p.rtv != UINT_MAX) r_->rtv_cpu.release(p.rtv);
    p = {};
}
bool LookMotion::copy_out(ID3D12Resource *motion, ID3D12Resource *depth, UINT w, UINT h) {
    if (!motion_.res || !depth_.res || motion_.width != w || motion_.height != h) return false;
    r_->transition(motion_.res.Get(), motion_.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    r_->transition(depth_.res.Get(), depth_.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_RESOURCE_STATES states[2]{D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COMMON};
    r_->transition(motion, states[0], D3D12_RESOURCE_STATE_COPY_DEST);
    r_->transition(depth, states[1], D3D12_RESOURCE_STATE_COPY_DEST);
    r_->list->CopyResource(motion, motion_.res.Get());
    r_->list->CopyResource(depth, depth_.res.Get());
    r_->transition(motion, states[0], D3D12_RESOURCE_STATE_COMMON);
    r_->transition(depth, states[1], D3D12_RESOURCE_STATE_COMMON);
    return true;
}
void LookMotion::read(Picture &p) {
    r_->transition(p.res.Get(), p.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
}

bool LookMotion::size(UINT w, UINT h, bool &made, ID3D12Resource *motion, ID3D12Resource *depth) {
    made = !kind_.res || kind_.width != w || kind_.height != h;
    if (made) {
        kept_ = false;
        if (!make(kind_, w, h, DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, true)) return false;
    }
    if (motion && depth)   // in place: the helper's pair (a new generation's when it changed; every pixel is drawn each frame)
        return (motion_.res.Get() == motion || take(motion_, motion, w, h, DXGI_FORMAT_R16G16_FLOAT)) &&
               (depth_.res.Get() == depth || take(depth_, depth, w, h, DXGI_FORMAT_R32_FLOAT));
    if (!made && motion_.res && !motion_.shared && depth_.res && !depth_.shared) return true;
    return make(motion_, w, h, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, true) &&
           make(depth_, w, h, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, true);
}
bool LookMotion::take(Picture &p, ID3D12Resource *res, UINT w, UINT h, DXGI_FORMAT format) {
    drop(p);
    const D3D12_RESOURCE_DESC d = res->GetDesc();
    if (d.Width != w || d.Height != h || d.Format != format || !(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) return false;
    p.res = res;
    p.state = D3D12_RESOURCE_STATE_COMMON;   // (as the link made it, and as each hand-off leaves it)
    D3D12_SHADER_RESOURCE_VIEW_DESC s{};
    s.Format = format; s.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    s.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; s.Texture2D.MipLevels = 1;
    p.srv = r_->srv_cpu.alloc();
    r_->dev->CreateShaderResourceView(res, &s, r_->srv_cpu.at(p.srv));
    p.rtv = r_->rtv_cpu.alloc();
    r_->dev->CreateRenderTargetView(res, nullptr, r_->rtv_cpu.at(p.rtv));
    p.width = w; p.height = h; p.format = format; p.shared = true;
    return true;
}
bool LookMotion::hand_over() {
    if (!motion_.shared || !depth_.shared) return false;
    r_->transition(motion_.res.Get(), motion_.state, D3D12_RESOURCE_STATE_COMMON);
    r_->transition(depth_.res.Get(), depth_.state, D3D12_RESOURCE_STATE_COMMON);
    return true;
}

bool LookMotion::prepare(const MotionFrame &f, const std::vector<MotionDraw> &draws, const XMFLOAT4X4 &vp, const XMFLOAT4X4 &previous_vp,
                         const D3D12_SAMPLER_DESC (&cut_samplers)[2]) {
    // The descriptor tables first (a full table ring waits for the GPU), one per distinct cut-out texture.
    no_texture_ = r_->gpu_srv_table(&r_->null_srv_2d, 1);
    draw_textures_.assign(draws.size(), no_texture_);
    bool cuts = false;
    SIZE_T last = 0; D3D12_GPU_DESCRIPTOR_HANDLE last_table = no_texture_;
    for (size_t i = 0; i < draws.size(); ++i) {
        if (draws[i].cut != 1 || !draws[i].texture.ptr) continue;
        cuts = true;
        if (draws[i].texture.ptr != last) { last = draws[i].texture.ptr; last_table = r_->gpu_srv_table(&draws[i].texture, 1); }
        draw_textures_[i] = last_table;
    }
    cut_samplers_[0] = cut_samplers_[1] = {};
    if (cuts) for (int c = 0; c < 2; ++c) cut_samplers_[c] = r_->gpu_sampler_table(&cut_samplers[c], 1);
    else { D3D12_SAMPLER_DESC plain{}; plain.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT; plain.AddressU = plain.AddressV = plain.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
           plain.MaxLOD = D3D12_FLOAT32_MAX; cut_samplers_[0] = cut_samplers_[1] = r_->gpu_sampler_table(&plain, 1); }
    size_t blocks = 0;
    for (size_t i = 0; i < draws.size(); ++i) blocks += !i || !same_constants(draws[i], draws[i - 1]);
    const auto up = r_->upload(256 * (2 + blocks), 256);   // the frame, a block of zeros (no attributes), the draws
    if (!up.cpu) return false;
    memset(up.cpu + 256 * (1 + blocks), 0, 256);
    no_attributes_ = {up.gpu + 256 * (1 + blocks), 256, 0};
    memcpy(up.cpu, &f, sizeof f);
    frame_constants_ = up.gpu;
    draw_constants_.resize(draws.size());
    const auto clip_now = XMLoadFloat4x4(&vp), clip_before = XMLoadFloat4x4(&previous_vp);
    size_t at = 0;
    for (size_t i = 0; i < draws.size(); ++i) {
        const auto &d = draws[i];
        if (!i || !same_constants(d, draws[i - 1])) {
            DrawConstants c{};
            XMStoreFloat4x4(&c.clip, XMLoadFloat4x4(&d.world) * clip_now);
            XMStoreFloat4x4(&c.previous_clip, XMLoadFloat4x4(&d.previous_world) * clip_before);
            c.draw[0] = float(d.kind) / 255.f; c.draw[1] = d.bias; c.draw[2] = d.cut == 1 && !d.texture.ptr ? 0.f : float(d.cut);
            memcpy(up.cpu + 256 * ++at, &c, sizeof c);
        }
        draw_constants_[i] = up.gpu + 256 * at;
    }
    return true;
}

void LookMotion::bind(D3D12_GPU_VIRTUAL_ADDRESS frame, const D3D12_CPU_DESCRIPTOR_HANDLE (&table)[5], UINT w, UINT h) {
    auto *l = r_->list;
    l->SetGraphicsRootSignature(root_.Get());
    l->SetGraphicsRootConstantBufferView(0, frame);
    l->SetGraphicsRootConstantBufferView(1, frame);   // replaced per draw by the replay
    l->SetGraphicsRootDescriptorTable(2, r_->gpu_srv_table(table, 5));
    const D3D12_VIEWPORT viewport{0, 0, float(w), float(h), 0, 1};
    const D3D12_RECT scissor{0, 0, LONG(w), LONG(h)};
    l->RSSetViewports(1, &viewport);
    l->RSSetScissorRects(1, &scissor);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void LookMotion::camera(D3D12_CPU_DESCRIPTOR_HANDLE depth) {
    for (Picture *p : {&motion_, &kind_, &depth_}) r_->transition(p->res.Get(), p->state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const D3D12_CPU_DESCRIPTOR_HANDLE targets[3]{r_->rtv_cpu.at(motion_.rtv), r_->rtv_cpu.at(kind_.rtv), r_->rtv_cpu.at(depth_.rtv)};
    r_->list->OMSetRenderTargets(3, targets, FALSE, nullptr);
    const D3D12_CPU_DESCRIPTOR_HANDLE table[5]{depth, r_->null_srv_2d, r_->null_srv_2d, r_->null_srv_2d, r_->null_srv_2d};
    bind(frame_constants_, table, motion_.width, motion_.height);
    r_->list->SetPipelineState(camera_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
}

size_t LookMotion::replay(const std::vector<MotionDraw> &draws) {
    auto *l = r_->list;
    l->SetPipelineState(replay_pso_.Get());
    D3D12_GPU_VIRTUAL_ADDRESS bound = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE texture{}, sampler{};
    D3D_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    for (size_t i = 0; i < draws.size(); ++i) {
        const auto &d = draws[i];
        if (draw_constants_[i] != bound) { bound = draw_constants_[i]; l->SetGraphicsRootConstantBufferView(1, bound); }
        if (draw_textures_[i].ptr != texture.ptr) { texture = draw_textures_[i]; l->SetGraphicsRootDescriptorTable(3, texture); }
        if (cut_samplers_[d.clamp ? 1 : 0].ptr != sampler.ptr) { sampler = cut_samplers_[d.clamp ? 1 : 0]; l->SetGraphicsRootDescriptorTable(4, sampler); }
        if (d.topology != topology) { topology = d.topology; l->IASetPrimitiveTopology(topology); }
        const D3D12_VERTEX_BUFFER_VIEW streams[3]{d.current, d.previous, d.attributes.BufferLocation ? d.attributes : no_attributes_};
        l->IASetVertexBuffers(0, 3, streams);
        l->IASetIndexBuffer(&d.indices);
        l->DrawIndexedInstanced(d.count, 1, d.first, 0, 0);
    }
    return draws.size();
}

D3D12_CPU_DESCRIPTOR_HANDLE LookMotion::view(const MotionFrame &f, D3D12_CPU_DESCRIPTOR_HANDLE world) {
    const UINT w = UINT(f.size[0]), h = UINT(f.size[1]);
    if ((view_.width != w || view_.height != h || !view_.res) && !make(view_, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, true))
        return world;
    const auto constants = r_->upload(sizeof f, 256);
    if (!constants.cpu) return world;
    memcpy(constants.cpu, &f, sizeof f);
    r_->ensure_open();   // the upload may have submitted the list
    for (Picture *p : {&motion_, &kind_, &depth_}) if (p->res) read(*p);
    if (kept_) read(kept_picture_);
    r_->transition(view_.res.Get(), view_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const auto target = r_->rtv_cpu.at(view_.rtv);
    r_->list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    const D3D12_CPU_DESCRIPTOR_HANDLE table[5]{srv_or_null(depth_), srv_or_null(motion_), srv_or_null(kind_), world,
                                              kept_ ? srv(kept_picture_) : r_->null_srv_2d};
    bind(constants.gpu, table, w, h);
    r_->list->SetPipelineState(view_pso_.Get());
    r_->list->DrawInstanced(3, 1, 0, 0);
    read(view_);
    return srv(view_);
}

bool LookMotion::keep(ID3D12Resource *world, D3D12_RESOURCE_STATES &state, DXGI_FORMAT srv_format, const float (&jitter)[2]) {
    const auto d = world->GetDesc();
    if ((!kept_picture_.res || kept_picture_.width != d.Width || kept_picture_.height != d.Height || kept_picture_.format != d.Format) &&
        !make(kept_picture_, UINT(d.Width), d.Height, d.Format, srv_format, false)) { kept_ = false; return false; }
    r_->transition(world, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    r_->transition(kept_picture_.res.Get(), kept_picture_.state, D3D12_RESOURCE_STATE_COPY_DEST);
    r_->list->CopyResource(kept_picture_.res.Get(), world);
    read(kept_picture_);
    kept_ = true;
    kept_jitter_[0] = jitter[0]; kept_jitter_[1] = jitter[1];
    return true;
}

bool LookMotion::measure(const MotionFrame &f, D3D12_CPU_DESCRIPTOR_HANDLE world) {
    if (!kept_ || !motion_.res) return false;
    const UINT64 bytes = totals_count * 4;
    if (!totals_ && !buffer(r_->dev, bytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                            D3D12_RESOURCE_STATE_COMMON, totals_)) return false;
    ComPtr<ID3D12Resource> readback;
    if (!spare_readbacks_.empty()) { readback = std::move(spare_readbacks_.back()); spare_readbacks_.pop_back(); }
    else if (!buffer(r_->dev, bytes, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, readback)) return false;
    const auto zeros = r_->upload(bytes, 16), constants = r_->upload(sizeof f, 256);
    if (!zeros.cpu || !constants.cpu) { spare_readbacks_.push_back(std::move(readback)); return false; }
    memset(zeros.cpu, 0, size_t(bytes));
    memcpy(constants.cpu, &f, sizeof f);
    r_->ensure_open();   // the uploads may have submitted the list
    auto *l = r_->list;
    r_->transition(totals_.Get(), totals_state_, D3D12_RESOURCE_STATE_COPY_DEST);
    l->CopyBufferRegion(totals_.Get(), 0, zeros.res, zeros.offset, bytes);
    r_->transition(totals_.Get(), totals_state_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    read(motion_); read(kind_); read(depth_); read(kept_picture_);
    l->SetComputeRootSignature(stats_root_.Get());
    l->SetPipelineState(stats_pso_.Get());
    l->SetComputeRootConstantBufferView(0, constants.gpu);
    const D3D12_CPU_DESCRIPTOR_HANDLE table[5]{srv(depth_), srv(motion_), srv(kind_), world, srv(kept_picture_)};
    l->SetComputeRootDescriptorTable(1, r_->gpu_srv_table(table, 5));
    l->SetComputeRootUnorderedAccessView(2, totals_->GetGPUVirtualAddress());
    const UINT w = UINT(f.size[0]), h = UINT(f.size[1]);
    l->Dispatch(((w + 1) / 2 + 15) / 16, ((h + 1) / 2 + 15) / 16, 1);
    r_->transition(totals_.Get(), totals_state_, D3D12_RESOURCE_STATE_COPY_SOURCE);
    l->CopyBufferRegion(readback.Get(), 0, totals_.Get(), 0, bytes);
    pending_.push_back({std::move(readback), r_->pending_value()});
    return true;
}

void LookMotion::collect(MotionStats &t) {
    if (!r_ || pending_.empty()) return;
    const uint64_t done = r_->completed();
    for (auto i = pending_.begin(); i != pending_.end();) {
        if (i->fence > done) { ++i; continue; }
        const D3D12_RANGE range{0, totals_count * 4}, none{};
        void *p = nullptr;
        if (SUCCEEDED(i->readback->Map(0, &range, &p))) {
            const auto *v = static_cast<const uint32_t *>(p);
            ++t.frames;
            for (unsigned k = 0; k < MotionKinds; ++k)
                for (unsigned c = 0; c < MotionStats::classes; ++c) {
                    const uint32_t *base = v + (k * MotionStats::classes + c) * stride;
                    t.pixels[k][c] += base[0];
                    for (unsigned m = 0; m < MotionStats::measures; ++m) {
                        t.sum[m][k][c] += base[1 + m];
                        for (unsigned b = 0; b < MotionStats::bins; ++b)
                            t.histogram[m][k][c][b] += base[1 + MotionStats::measures + m * MotionStats::bins + b];
                    }
                }
            t.skipped += v[totals_count - 1];
            i->readback->Unmap(0, &none);
        }
        spare_readbacks_.push_back(std::move(i->readback));
        i = pending_.erase(i);
    }
}
}
