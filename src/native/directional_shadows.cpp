#include "directional_shadows.hpp"
#include "game.hpp"
#include "pipeline.hpp"
#include "xi.hpp"
#include "scenery_renderer.hpp"
#ifdef XI12_ACTOR_HANDOFF
#include "owned_actor_renderer.hpp"
#endif
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <d3dcompiler.h>
#include <tuple>

namespace xi12::native {
using Microsoft::WRL::ComPtr;

namespace {
constexpr UINT map_size = 4096;
constexpr UINT player_map_size = 1024;
constexpr float player_map_radius = 8.f;
constexpr char shader[] = R"(
cbuffer Shadow : register(b0) { row_major float4x4 world_to_light; }
float4 vs_main(float3 position : POSITION) : SV_Position {
    return mul(float4(position, 1), world_to_light);
}
struct ActorVertex { float4 position : SV_Position; float2 uv : TEXCOORD; };
ActorVertex actor_vs(float3 position : POSITION, float2 uv : TEXCOORD) {
    ActorVertex o;
    o.position = vs_main(position);
    o.uv = uv;
    return o;
}
Texture2D actor_texture : register(t0);
SamplerState actor_sampler : register(s0);
void actor_ps(ActorVertex v) {
    // Native opaque actor stage 0/1 alpha combiners and byte GREATER 69.
    const float factor = 128.0 / 255.0;
    float a = saturate(actor_texture.Sample(actor_sampler, v.uv).a * (2 * factor));
    a = saturate(a * (4 * factor));
    clip(floor(a * 255 + .5) - 69.5);
}
struct CutoutVertex { float4 position : SV_Position; float2 uv : TEXCOORD; float alpha : COLOR; };
CutoutVertex cutout_vs(float3 position : POSITION, float4 color : COLOR, float2 uv : TEXCOORD,
    float4 w0 : WORLD0, float4 w1 : WORLD1, float4 w2 : WORLD2, float4 w3 : WORLD3) {
    CutoutVertex o;
    float4 world = position.x * w0 + position.y * w1 + position.z * w2 + w3;
    o.position = mul(world, world_to_light);
    o.uv = uv;
    o.alpha = color.a;
    return o;
}
ByteAddressBuffer cutout_poses : register(t9);
CutoutVertex cutout_atlas_vs(uint vertex : SV_VertexID, uint pose : POSE,
    float4 color : COLOR, float2 uv : TEXCOORD, float4 w0 : WORLD0, float4 w1 : WORLD1,
    float4 w2 : WORLD2, float4 w3 : WORLD3) {
    const uint stride = cutout_poses.Load(0);
    const float3 position = asfloat(cutout_poses.Load3(4 + pose * stride + vertex * 12));
    return cutout_vs(position, color, uv, w0, w1, w2, w3);
}
void cutout_ps(CutoutVertex v) {
    float a = saturate(4 * v.alpha * actor_texture.Sample(actor_sampler, v.uv).a);
    clip(floor(a * 255 + .5) - 96.5);
}
)";

template <class T> T member(uintptr_t object, uint32_t offset) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void *>(object + offset), sizeof value);
    return value;
}
}

bool DirectionalShadows::init(Device &device, Renderer &renderer, const WorldCasterLayout &layout, bool actor_caster,
    bool cutout_casters, const TransportCasterLayout &transport) {
    device_ = &device;
    renderer_ = &renderer;
    layout_ = layout;
    transport_ = transport;
    if (cfg_int("native.sun_moon_fixed_casters", 1)) {
        fixed_enabled_ = layout.fixed.record_step != 0;
        if (!fixed_enabled_)
            log("native: sun/moon fixed caster unavailable (unverified placement traversal)");
    }
    bool near_requested = cfg_int("native.sun_moon_near_world", 1) != 0;
    const auto create_pipeline = [&](const D3D12_GRAPHICS_PIPELINE_STATE_DESC &desc,
        ComPtr<ID3D12PipelineState> &base, ComPtr<ID3D12PipelineState> &focused) {
        const auto result = renderer.dev->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&base));
        if (SUCCEEDED(result) && near_requested) {
            auto filtered = desc;
            // The six-texel PCF footprint reaches three texels from the receiver.
            // Raster slope bias must cover it, not just the original 2x2 compare.
            filtered.RasterizerState.SlopeScaledDepthBias = 3.f;
            renderer.dev->CreateGraphicsPipelineState(&filtered, IID_PPV_ARGS(&focused));
        }
        return result;
    };
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "sun_moon_depth", nullptr, nullptr, "vs_main", "vs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        log("native: sun/moon depth shader failed (%s)", errors ? static_cast<const char *>(errors->GetBufferPointer()) : "");
        return false;
    }
    const D3D12_INPUT_ELEMENT_DESC position{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
        D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = renderer.root;
    desc.VS = {code->GetBufferPointer(), code->GetBufferSize()};
    desc.InputLayout = {&position, 1};
    desc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.SampleDesc.Count = 1;
    desc.SampleMask = UINT_MAX;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    desc.RasterizerState.SlopeScaledDepthBias = 1.f;
    desc.DepthStencilState.DepthEnable = TRUE;
    desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = desc.DSVFormat;
    clear.DepthStencil.Depth = 1.f;
    ready_ = SUCCEEDED(create_pipeline(desc, caster_pso_, near_caster_pso_)) &&
        depth_.create(device_, map_size, map_size, 1, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D32, D3DPOOL_DEFAULT, false, &clear);
    if (!ready_)
        log("native: sun/moon depth pipeline or resource creation failed");
    detail_requested_ = cfg_int("native.sun_moon_player_detail", 1) != 0 || near_requested;
    const auto compile = [&](const char *entry, const char *target, ID3DBlob **out) {
        return SUCCEEDED(D3DCompile(shader, sizeof(shader) - 1, "sun_moon_depth", nullptr, nullptr, entry, target,
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, nullptr));
    };
    if (ready_ && actor_caster) {
        const D3D12_INPUT_ELEMENT_DESC actor_layout[]{position,
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
        ComPtr<ID3DBlob> vs, ps;
        if (compile("actor_vs", "vs_5_0", &vs) && compile("actor_ps", "ps_5_0", &ps)) {
            desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
            desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
            desc.InputLayout = {actor_layout, UINT(std::size(actor_layout))};
            desc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
            create_pipeline(desc, actor_pso_, near_actor_pso_);
        }
        log("native: sun/moon player caster pipeline %s", actor_pso_ ? "ready" : "unavailable");
        if (actor_pso_ && cfg_int("native.sun_moon_player_detail", 1)) {
            if (!detail_depth_.create(device_, player_map_size, player_map_size, 1, 1, D3DUSAGE_DEPTHSTENCIL,
                    D3DFMT_D32, D3DPOOL_DEFAULT, false, &clear))
                detail_depth_.destroy(device_);
            log("native: sun/moon player detail map %s", player_detail() ? "ready" : "unavailable");
        }
    }
    if (ready_ && cutout_casters && layout.cutout.asset_kind) {
        const D3D12_INPUT_ELEMENT_DESC cutout_layout[]{position,
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"WORLD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"WORLD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"WORLD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"WORLD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1}};
        ComPtr<ID3DBlob> vs, ps;
        if (compile("cutout_vs", "vs_5_0", &vs) && compile("cutout_ps", "ps_5_0", &ps)) {
            desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
            desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
            desc.InputLayout = {cutout_layout, UINT(std::size(cutout_layout))};
            desc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
            create_pipeline(desc, cutout_pso_, near_cutout_pso_);
            if (cutout_pso_ && cfg_int("native.sun_moon_cutout_pose_atlas", 1)) {
                ComPtr<ID3DBlob> atlas_vs;
                if (compile("cutout_atlas_vs", "vs_5_0", atlas_vs.GetAddressOf())) {
                    auto atlas_desc = desc;
                    std::array<D3D12_INPUT_ELEMENT_DESC, std::size(cutout_layout)> input;
                    std::copy(std::begin(cutout_layout) + 1, std::end(cutout_layout), input.begin());
                    input.back() = {"POSE", 0, DXGI_FORMAT_R32_UINT, 2, 64, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1};
                    atlas_desc.VS = {atlas_vs->GetBufferPointer(), atlas_vs->GetBufferSize()};
                    atlas_desc.InputLayout = {input.data(), UINT(input.size())};
                    create_pipeline(atlas_desc, cutout_atlas_pso_, near_cutout_atlas_pso_);
                }
                log("native: sun/moon cutout pose atlas pipeline %s", cutout_atlas_pso_ ? "ready" : "unavailable");
                cutout_order_enabled_ = cutout_atlas_pso_ && cfg_int("native.sun_moon_cutout_asset_order", 1);
            }
            if (cutout_pso_ && layout.cutout.packed_mode && cfg_int("native.sun_moon_packed_cutouts", 1)) {
                std::array<D3D12_INPUT_ELEMENT_DESC, std::size(cutout_layout)> packed_layout;
                std::copy(std::begin(cutout_layout), std::end(cutout_layout), packed_layout.begin());
                packed_layout[1].InputSlot = packed_layout[2].InputSlot = 0;
                packed_layout[1].AlignedByteOffset = 24;
                packed_layout[2].AlignedByteOffset = 28;
                desc.InputLayout = {packed_layout.data(), UINT(packed_layout.size())};
                create_pipeline(desc, packed_cutout_pso_, near_packed_cutout_pso_);
            }
        }
    }
    if (cutout_casters)
        log("native: sun/moon scenery cutout pipeline %s", cutout_pso_ ? "ready" : "unavailable");
    if (packed_cutout_pso_)
        log("native: sun/moon packed cutout pipeline ready");
    const bool near_pipelines = near_caster_pso_ && (!actor_pso_ || near_actor_pso_) &&
        (!cutout_pso_ || near_cutout_pso_) && (!cutout_atlas_pso_ || near_cutout_atlas_pso_) &&
        (!packed_cutout_pso_ || near_packed_cutout_pso_);
    if (ready_ && near_requested && near_pipelines) {
        if (!near_depth_.create(device_, map_size, map_size, 1, 1, D3DUSAGE_DEPTHSTENCIL,
                D3DFMT_D32, D3DPOOL_DEFAULT, false, &clear))
            near_depth_.destroy(device_);
    }
    if (near_requested)
        log("native: sun/moon near world map %s", near_depth_.res ? "ready" :
            near_pipelines ? "unavailable (depth allocation)" : "unavailable (depth pipelines)");
    if (cutout_pso_ && wind_ && cfg_int("native.sun_moon_early_wind", 1))
        wind_->start(renderer, layout_, cfg_int("native.sun_moon_wind_initialize", 1) != 0, false);
    return ready_;
}

void DirectionalShadows::shutdown() {
    if (!renderer_)
        return;
    retire_mesh();
    retire_static_casters();
    depth_.destroy(device_);
    detail_depth_.destroy(device_);
    renderer_->release_later(caster_pso_.Detach());
    renderer_->release_later(actor_pso_.Detach());
    renderer_->release_later(cutout_pso_.Detach());
    renderer_->release_later(packed_cutout_pso_.Detach());
    renderer_->release_later(cutout_atlas_pso_.Detach());
    near_depth_.destroy(device_);
    renderer_->release_later(near_caster_pso_.Detach());
    renderer_->release_later(near_actor_pso_.Detach());
    renderer_->release_later(near_cutout_pso_.Detach());
    renderer_->release_later(near_packed_cutout_pso_.Detach());
    renderer_->release_later(near_cutout_atlas_pso_.Detach());
    renderer_ = nullptr;
}

bool DirectionalShadows::upload_mesh(const CasterMesh &mesh) {
    const UINT vb_bytes = UINT(mesh.positions.size() * sizeof(mesh.positions[0]));
    const UINT ib_bytes = UINT(mesh.strips.size() * sizeof(mesh.strips[0]));
    const UINT64 total = UINT64(vb_bytes) + ib_bytes;
    auto &r = *renderer_;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = total;
    desc.Height = 1;
    desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON,
            nullptr, IID_PPV_ARGS(&mesh_))))
        return false;
    const auto upload = r.upload(total, 16);
    if (!upload.cpu) {
        mesh_.Reset();
        return false;
    }
    std::memcpy(upload.cpu, mesh.positions.data(), vb_bytes);
    std::memcpy(upload.cpu + vb_bytes, mesh.strips.data(), ib_bytes);
    r.ensure_open();
    auto state = D3D12_RESOURCE_STATE_COMMON;
    r.transition(mesh_.Get(), state, D3D12_RESOURCE_STATE_COPY_DEST);
    r.list->CopyBufferRegion(mesh_.Get(), 0, upload.res, upload.offset, total);
    r.transition(mesh_.Get(), state, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);
    vertices_ = {mesh_->GetGPUVirtualAddress(), vb_bytes, sizeof(mesh.positions[0])};
    indices_ = {mesh_->GetGPUVirtualAddress() + vb_bytes, ib_bytes, DXGI_FORMAT_R32_UINT};
    bounds_ = mesh.bounds;
    return true;
}

void DirectionalShadows::retire_static_casters() {
    if (static_mesh_)
        renderer_->release_later(static_mesh_.Detach());
    static_scene_ = nullptr;
    static_epoch_ = static_passes_ = UINT64_MAX;
    static_pieces_ = 0;
    static_still_indices_ = static_moving_indices_ = 0;
    static_moving_pieces_ = 0;
    static_built_ = false;
}

void DirectionalShadows::update_static_casters(const SceneRegistry &scene, SceneryRenderer &scenery) {
    if (!static_control_) {
        if (static_built_)
            retire_static_casters();
        scenery.static_casters_active(false);
        return;
    }
    if (static_built_ && static_scene_ == &scene && static_epoch_ == scene.epoch && static_passes_ == scene.full_passes)
        return;
    retire_static_casters();
    static_built_ = true;
    static_scene_ = &scene;
    static_epoch_ = scene.epoch;
    static_passes_ = scene.full_passes;
    StaticCasterMesh mesh;
    if (!scenery.collect_static_casters(scene, mesh, moving_control_))
        return;   // every piece stays piece by piece
    const UINT vb_bytes = UINT(mesh.positions.size() * sizeof(mesh.positions[0]));
    const UINT ib_bytes = UINT(mesh.indices.size() * sizeof(mesh.indices[0]));
    const UINT64 total = UINT64(vb_bytes) + ib_bytes;
    auto &r = *renderer_;
    D3D12_HEAP_PROPERTIES heap{}, staging_heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    staging_heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = total;
    desc.Height = 1;
    desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    // Its own staging buffer: a zone's merged mesh can be tens of megabytes, more than the per-frame ring should give.
    ComPtr<ID3D12Resource> staging;
    void *cpu = nullptr;
    const D3D12_RANGE nothing_read{0, 0};
    if (FAILED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON,
            nullptr, IID_PPV_ARGS(&static_mesh_))) ||
        FAILED(r.dev->CreateCommittedResource(&staging_heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr, IID_PPV_ARGS(&staging))) ||
        FAILED(staging->Map(0, &nothing_read, &cpu))) {
        static_mesh_.Reset();
        log("native: sun/moon owned still casters: %llu bytes could not be allocated; piece by piece", total);
        return;
    }
    std::memcpy(cpu, mesh.positions.data(), vb_bytes);
    std::memcpy(static_cast<uint8_t *>(cpu) + vb_bytes, mesh.indices.data(), ib_bytes);
    staging->Unmap(0, nullptr);
    r.ensure_open();
    auto state = D3D12_RESOURCE_STATE_COMMON;
    r.transition(static_mesh_.Get(), state, D3D12_RESOURCE_STATE_COPY_DEST);
    r.list->CopyBufferRegion(static_mesh_.Get(), 0, staging.Get(), 0, total);
    r.transition(static_mesh_.Get(), state, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);
    r.release_later(staging.Detach());
    static_vertices_ = {static_mesh_->GetGPUVirtualAddress(), vb_bytes, sizeof(mesh.positions[0])};
    static_indices_ = {static_mesh_->GetGPUVirtualAddress() + vb_bytes, ib_bytes, DXGI_FORMAT_R32_UINT};
    static_pieces_ = mesh.pieces;
    static_still_indices_ = mesh.moving_first;
    static_moving_indices_ = UINT(mesh.indices.size()) - mesh.moving_first;
    static_moving_pieces_ = mesh.moving_pieces;
    scenery.static_casters_active(true);
    ++static_generations_;
    log("native: sun/moon owned still casters generation=%llu epoch=%llu full_pass=%llu pieces=%u left_piece_by_piece=%zu vertices=%zu triangles=%zu bytes=%llu moving_pieces=%u moving_triangles=%u moving_left_piece_by_piece=%zu",
        static_generations_, scene.epoch, scene.full_passes, mesh.pieces, scenery.static_rest(), mesh.positions.size(),
        mesh.indices.size() / 3, total, mesh.moving_pieces, static_moving_indices_ / 3, scenery.moving_rest());
}

void DirectionalShadows::retire_mesh() {
    renderer_->release_later(mesh_.Detach());
    valid_ = false;
    zone_renderer_ = 0;
    pools_ = {};
    cutout_placements_.clear();
    for (auto &atlas : cutout_atlases_)
        renderer_->release_later(atlas.buffer.Detach());
    cutout_atlases_.clear();
    cutout_asset_order_.clear();
    if (wind_) wind_->forget_casters();
    rigid_assets_.clear();
    fixed_map_worlds_.clear();
    fixed_map_draws_.clear();
    previous_cutouts_ = false;
    previous_rigid_ = false;
}

DirectionalShadows::RigidAsset DirectionalShadows::read_rigid_asset(uintptr_t asset, uintptr_t groups) const {
    using namespace DirectX;
    const auto stride = member<UINT>(asset, layout_.asset_stride);
    RigidAsset geometry{asset, groups, stride, renderer_->frame, {}, {}};
    if (stride < sizeof(XMFLOAT3) || member<UINT>(asset, layout_.asset_topology) != D3DPT_TRIANGLESTRIP)
        return geometry;
    auto lower = XMVectorReplicate(FLT_MAX), upper = XMVectorReplicate(-FLT_MAX);
    const auto group_count = member<UINT>(asset, layout_.asset_group_count);
    for (UINT i = 0; i < group_count; ++i, groups += layout_.group_step) {
        const auto count = member<UINT>(groups, 0);
        auto part = member<uintptr_t>(groups, sizeof(UINT));
        for (UINT j = 0; j < count; ++j, part += layout_.mesh_step) {
            if (member<int16_t>(part, layout_.mesh_blend))
                continue;
            auto *buffer = member<VertexBuffer8 *>(part, layout_.mesh_buffer);
            const auto triangles = member<UINT>(part, layout_.mesh_triangles);
            D3DVERTEXBUFFER_DESC desc;
            if (!buffer || !triangles || FAILED(buffer->GetDesc(&desc)) || (desc.Usage & D3DUSAGE_DYNAMIC) ||
                uint64_t(desc.Size) != (uint64_t(triangles) + 2) * stride)
                continue;
            BYTE *data;
            if (FAILED(buffer->Lock(0, desc.Size, &data, D3DLOCK_READONLY)))
                continue;
            for (UINT n = 0; n < triangles + 2; ++n, data += stride) {
                XMFLOAT3 position;
                std::memcpy(&position, data, sizeof position);
                const auto point = XMLoadFloat3(&position);
                lower = XMVectorMin(lower, point);
                upper = XMVectorMax(upper, point);
            }
            buffer->Unlock();
            geometry.parts.push_back({ComPtr<VertexBuffer8>(buffer), triangles + 2});
        }
    }
    XMStoreFloat3(&geometry.bounds.min, lower);
    XMStoreFloat3(&geometry.bounds.max, upper);
    return geometry;
}

void DirectionalShadows::prepare_transports(CasterBounds &bounds,const SceneRegistry *owned) {
    using namespace DirectX;
    using Identity = void(__thiscall *)(D3DMATRIX *);
    using Rotate = void(__thiscall *)(D3DMATRIX *, float);
    using Translate = void(__thiscall *)(D3DMATRIX *, const XMFLOAT3 *);
    auto lower = XMLoadFloat3(&bounds.min), upper = XMLoadFloat3(&bounds.max);
    for (auto actor = member<uintptr_t>(transport_.actor_head, 0); actor; actor = member<uintptr_t>(actor, transport_.actor_next)) {
        const auto table = member<uintptr_t>(actor, 0);
        if (member<uintptr_t>(table, 0x288) != transport_.draw ||
            member<uintptr_t>(table, 0x1bc) != transport_.position_getter ||
            member<uintptr_t>(table, 0x1c0) != transport_.angles_getter ||
            (member<uint8_t>(actor, transport_.hidden_flags) & transport_.hidden_bit))
            continue;
        if(owned && owned->rigid_models) {
            const auto i=owned->objects.find((uint64_t(unsigned(SceneFamily::Transport)+1)<<56)|actor);
            if(i!=owned->objects.end() && owned_scenery_geometry(i->second))continue;   // ours: the owned path casts it
        }
        const auto resource = member<uintptr_t>(actor, transport_.resource);
        const auto asset = resource ? member<uintptr_t>(resource, transport_.asset) : 0;
        if (!asset)
            continue;
        const auto pose = member<XMFLOAT3>(actor, transport_.position);
        const auto angles = member<XMFLOAT3>(actor, transport_.angles);
        alignas(16) D3DMATRIX world;
        reinterpret_cast<Identity>(transport_.identity)(&world);
        reinterpret_cast<Rotate>(transport_.rotate_z)(&world, angles.z);
        reinterpret_cast<Rotate>(transport_.rotate_y)(&world, angles.y);
        reinterpret_cast<Rotate>(transport_.rotate_x)(&world, angles.x);
        alignas(16) const XMFLOAT4 translated{pose.x,pose.y,pose.z,0};
        reinterpret_cast<Translate>(transport_.translate)(&world,reinterpret_cast<const XMFLOAT3 *>(&translated));
        XMFLOAT4X4 world_matrix;
        std::memcpy(&world_matrix, &world, sizeof world);
        if (append_rigid(asset, world_matrix, lower, upper)) {
        }
    }
    XMStoreFloat3(&bounds.min, lower);
    XMStoreFloat3(&bounds.max, upper);
}

bool DirectionalShadows::append_rigid(uintptr_t asset, const DirectX::XMFLOAT4X4 &world, DirectX::XMVECTOR &lower, DirectX::XMVECTOR &upper) {
    using namespace DirectX;
    const auto groups = member<uintptr_t>(asset, layout_.asset_groups);
    if (!groups)
        return false;
    auto geometry = std::find_if(rigid_assets_.begin(), rigid_assets_.end(), [&](const auto &entry) {
        return entry.asset == asset && entry.groups == groups;
    });
    if (geometry == rigid_assets_.end()) {
        auto loaded = read_rigid_asset(asset, groups);
        if (loaded.parts.empty())
            return false;
        geometry = rigid_assets_.insert(rigid_assets_.end(), std::move(loaded));
    }
    geometry->seen = renderer_->frame;
    const auto transform = UINT(rigid_worlds_.size());
    rigid_worlds_.push_back(world);
    const auto &min = geometry->bounds.min;
    const auto &max = geometry->bounds.max;
    const auto matrix = XMLoadFloat4x4(&world);
    for (UINT i = 0; i < 8; ++i) {
        const auto point = XMVector3Transform(XMVectorSet(i & 1 ? max.x : min.x, i & 2 ? max.y : min.y,
            i & 4 ? max.z : min.z, 1), matrix);
        lower = XMVectorMin(lower, point);
        upper = XMVectorMax(upper, point);
    }
    for (auto &part : geometry->parts) {
        const auto address = part.buffer->buf.gpu_address(device_);
        if (address)
            rigid_draws_.push_back({{address, part.buffer->buf.size, geometry->stride}, part.count, transform});
    }
    return true;
}

void DirectionalShadows::prepare_fixed(uintptr_t renderer, CasterBounds &bounds,const SceneRegistry *owned) {
    using namespace DirectX;
    auto lower = XMLoadFloat3(&bounds.min), upper = XMLoadFloat3(&bounds.max);
    const auto &f = layout_.fixed;
    const auto capacity = (f.placement_count - f.placements) / sizeof(uint32_t);
    for (unsigned i = 0; i < 2; ++i, renderer += layout_.pool_step) {
        const auto pool = renderer + layout_.pool_mode;
        const auto mode = member<uint32_t>(pool, 0);
        if (!mode || mode == 3)
            continue;
        const auto count = member<int32_t>(pool, f.count);
        auto record = member<uintptr_t>(pool, f.records);
        if (!record)
            continue;
        for (int32_t j = 0; j < count; ++j, record += f.record_step) {
            const auto placements = member<uint8_t>(record, f.placement_count);
            if (placements > capacity)
                continue;
            for (unsigned k = 0; k < placements; ++k) {
                const auto placement = member<uintptr_t>(record, f.placements + k * sizeof(uint32_t));
                if(owned) if(const auto object=owned->placement_object(placement);object && owned_scenery_geometry(*object)) continue;
                if (!placement || member<uint8_t>(placement, layout_.placement_active) ||
                    member<int16_t>(placement, layout_.placement_alpha_mode))
                    continue;
                const auto asset = member<uintptr_t>(placement, layout_.placement_lod);
                if (!asset)
                    continue;
                const auto format = member<DWORD>(asset, f.vertex_format);
                if (!(format & 0x80000000) && (format & D3DFVF_POSITION_MASK) == D3DFVF_XYZ)
                    append_rigid(asset, member<XMFLOAT4X4>(placement, layout_.placement_world), lower, upper);
            }
        }
    }
    XMStoreFloat3(&bounds.min, lower);
    XMStoreFloat3(&bounds.max, upper);
}

void DirectionalShadows::prepare_cutouts(bool packed_cutouts) {
    const bool atlas_enabled = cutout_atlas_pso_ && cutout_atlas_control_;
    if (atlas_enabled && cutout_order_enabled_ && cutout_order_control_) {
        gather_cutout_instances(cutout_asset_order_, layout_, packed_cutouts, cutout_instances_, false);
        // The retained asset order survives changes to per-placement pose.
        // Only an asset without all current poses in the atlas needs sorting.
        auto first = cutout_instances_.begin();
        while (first != cutout_instances_.end()) {
            const auto asset = first->asset;
            const auto end = std::find_if(first + 1, cutout_instances_.end(),
                [asset](const auto &instance) { return instance.asset != asset; });
            const auto *atlas = cutout_pose_asset(asset);
            if (!atlas || !std::all_of(first, end, [atlas](const auto &instance) { return (atlas->poses & (1u << instance.pose)) != 0; }))
                std::sort(first, end, [](const auto &a, const auto &b) { return a.pose < b.pose; });
            first = end;
        }
    } else {
        gather_cutout_instances(cutout_placements_, layout_, packed_cutouts, cutout_instances_);
    }
    if (cutout_instances_.empty())
        return;
    auto &r = *renderer_;
    UINT stride = sizeof(D3DMATRIX);
    if (atlas_enabled)
        stride += sizeof(uint32_t);
    const auto bytes = UINT(cutout_instances_.size() * stride);
    const auto upload = r.upload(bytes, 16);
    if (!upload.cpu)
        return;
    cutout_worlds_ = {upload.gpu, bytes, stride};
    auto *dst = upload.cpu;
    for (const auto &instance : cutout_instances_) {
        std::memcpy(dst, reinterpret_cast<const void *>(instance.world), sizeof(D3DMATRIX));
        if (atlas_enabled)
            std::memcpy(dst + sizeof(D3DMATRIX), &instance.pose, sizeof(uint32_t));
        dst += stride;
    }
    for (UINT first = 0, next; first < cutout_instances_.size(); first = next) {
        const auto &instance = cutout_instances_[first];
        next = first + 1;
        const auto *atlas = atlas_enabled ? cutout_pose_asset(instance.asset) : nullptr;
        if (atlas && !(atlas->poses & (1u << instance.pose)))
            atlas = nullptr;
        while (next < cutout_instances_.size() && cutout_instances_[next].asset == instance.asset &&
            (atlas ? (atlas->poses & (1u << cutout_instances_[next].pose)) != 0 : cutout_instances_[next].pose == instance.pose))
            ++next;
        add_cutout_draws(instance.asset, instance.pose, first, next - first, atlas);
    }
}

const DirectionalShadows::CutoutPoseAsset *DirectionalShadows::cutout_pose_asset(uintptr_t asset) {
    const auto &c = layout_.cutout;
    if (member<uint32_t>(asset, c.asset_kind) != 2)
        return nullptr;
    const auto groups = member<uintptr_t>(asset, layout_.asset_groups);
    const auto group_count = member<uint32_t>(asset, layout_.asset_group_count);
    for (const auto &entry : cutout_atlases_)
        if (entry.asset == asset && entry.groups == groups && entry.group_count == group_count)
            return entry.buffer ? &entry : nullptr;
    auto &entry = cutout_atlases_.emplace_back();
    entry.asset = asset;
    entry.groups = groups;
    entry.group_count = group_count;

    const auto pose_limit = (c.mesh_attributes - c.mesh_pose_buffers) / sizeof(uint32_t);
    if (pose_limit > 32)
        return nullptr;
    std::vector<uint8_t> payload;
    uint32_t common_poses = UINT32_MAX;
    auto group = groups;
    for (uint32_t j = 0; j < group_count; ++j, group += layout_.group_step) {
        const auto count = member<uint32_t>(group, 0);
        auto part = member<uintptr_t>(group, sizeof(uint32_t));
        for (uint32_t k = 0; k < count; ++k, part += layout_.mesh_step) {
            if (member<int16_t>(part, layout_.mesh_blend))
                continue;
            std::array<const BufferStore *, 32> buffers{};
            uint32_t valid = 0, stride = 0;
            for (unsigned pose = 0; pose < pose_limit; ++pose) {
                const auto *vb = member<VertexBuffer8 *>(part, c.mesh_pose_buffers + pose * sizeof(uint32_t));
                if (!vb || vb->buf.dynamic || !vb->buf.size || vb->buf.size % 12 || vb->buf.shadow.size() != vb->buf.size)
                    continue;
                if (!stride)
                    stride = vb->buf.size;
                if (vb->buf.size != stride)
                    continue;
                buffers[pose] = &vb->buf;
                valid |= 1u << pose;
            }
            common_poses &= valid;
            if (!common_poses || uint64_t(stride) * pose_limit > UINT32_MAX - 4)
                return nullptr;
            const auto offset = (payload.size() + 15) & ~size_t(15);
            payload.resize(offset + 4 + size_t(stride) * pose_limit);
            std::memcpy(payload.data() + offset, &stride, sizeof stride);
            for (unsigned pose = 0; pose < pose_limit; ++pose)
                if (buffers[pose])
                    std::memcpy(payload.data() + offset + 4 + size_t(pose) * stride, buffers[pose]->shadow.data(), stride);
            entry.parts.emplace_back(part, offset);
        }
    }
    if (payload.empty())
        return nullptr;
    auto &r = *renderer_;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = payload.size();
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> buffer;
    if (FAILED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr, IID_PPV_ARGS(&buffer))))
        return nullptr;
    const auto upload = r.upload(payload.size(), 16);
    if (!upload.cpu)
        return nullptr;
    std::memcpy(upload.cpu, payload.data(), payload.size());
    r.list->CopyBufferRegion(buffer.Get(), 0, upload.res, upload.offset, payload.size());
    auto state = D3D12_RESOURCE_STATE_COPY_DEST;
    r.transition(buffer.Get(), state, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    entry.buffer = std::move(buffer);
    entry.poses = common_poses;
    cutout_atlas_bytes_ += payload.size();
    return &entry;
}

void DirectionalShadows::add_cutout_draws(uintptr_t asset, unsigned pose, UINT first, UINT instances, const CutoutPoseAsset *atlas) {
    auto &r = *renderer_;
    const auto &c = layout_.cutout;
    const bool packed = member<uint32_t>(asset, c.asset_kind) == 3;
    const auto group_count = member<uint32_t>(asset, layout_.asset_group_count);
    auto group = member<uintptr_t>(asset, layout_.asset_groups);
    for (uint32_t j = 0; j < group_count; ++j, group += layout_.group_step) {
        const auto count = member<uint32_t>(group, 0);
        auto part = member<uintptr_t>(group, sizeof(uint32_t));
        for (uint32_t k = 0; k < count; ++k, part += layout_.mesh_step) {
            if (member<int16_t>(part, layout_.mesh_blend))
                continue;
            auto *position = member<VertexBuffer8 *>(part, packed ? c.packed_vertices : c.mesh_pose_buffers + pose * sizeof(uint32_t));
            auto *attributes = packed ? nullptr : member<VertexBuffer8 *>(part, c.mesh_attributes);
            auto *indices = packed ? nullptr : member<IndexBuffer8 *>(part, c.mesh_indices);
            const auto triangles = member<uint32_t>(part, packed ? c.packed_triangles : layout_.mesh_triangles);
            const auto record = member<uintptr_t>(part, c.mesh_texture);
            if (!position || (!packed && (!attributes || !indices)) || !record || !triangles ||
                (packed && uint64_t(triangles) * 3 * c.packed_stride > position->buf.size))
                continue;
            auto *texture = member<IDirect3DBaseTexture8 *>(record, c.texture_primary);
            if (!texture)
                texture = member<IDirect3DBaseTexture8 *>(record, c.texture_alternate);
            if (!texture || texture->GetType() != D3DRTYPE_TEXTURE)
                continue;
            auto &image = static_cast<Texture8 *>(texture)->img;
            if (!image.res || image.srv == UINT(-1))
                continue;
            image.upload_dirty(device_);
            r.transition(image.res, image.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            D3D12_GPU_VIRTUAL_ADDRESS poses = 0;
            if (atlas) {
                const auto found = std::find_if(atlas->parts.begin(), atlas->parts.end(),
                    [part](const auto &entry) { return entry.first == part; });
                if (found != atlas->parts.end())
                    poses = atlas->buffer->GetGPUVirtualAddress() + found->second;
            }
            const auto vb = poses ? 0 : position->buf.gpu_address(device_);
            const auto ab = attributes ? attributes->buf.gpu_address(device_) : 0;
            const auto ib = indices ? indices->buf.gpu_address(device_) : 0;
            if ((!vb && !poses) || (!packed && (!ab || !ib)))
                continue;
            const D3D12_INDEX_BUFFER_VIEW index = indices ? D3D12_INDEX_BUFFER_VIEW{ib, indices->buf.size,
                indices->format == D3DFMT_INDEX16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT} : D3D12_INDEX_BUFFER_VIEW{};
            cutout_draws_.push_back({{{vb, position->buf.size, packed ? c.packed_stride : 12},
                {ab, attributes ? attributes->buf.size : 0, 24}}, index,
                r.srv_cpu.at(image.srv), triangles * 3, first, instances});
            cutout_draws_.back().poses = poses;
        }
    }
}

bool DirectionalShadows::record(const ZoneLight &light, const std::vector<ActorShadowDraw> &actors,
    bool enable_cutouts, bool enable_transports, bool enable_fixed, bool reuse_fixed, const D3D12_SAMPLER_DESC *packed_sampler,
    size_t player_draws, const float *player_origin, const float *near_origin,const SceneRegistry *scene,SceneryRenderer *scenery,OwnedActorRenderer *owned_actor) {
    receiver_ready_ = false;
    detail_active_ = false;
    near_world_active_ = false;
    if (near_depth_.res)
        binding_epoch_ = UINT64_MAX;
    if (!ready_)
        return false;
    if (!light.player) {
        if (zone_renderer_)
            retire_mesh();
        if (static_built_)
            retire_static_casters();
        return false;
    }
    const auto pools = world_caster_pools(light.renderer, layout_);
    if (zone_renderer_ != light.renderer || pools_ != pools || owned_surface_version_!=(scene?scene->surface_version:UINT64_MAX)) {
        retire_mesh();
        zone_renderer_ = light.renderer;
        pools_ = pools;
        auto mesh = collect_world_casters(pools, layout_, cutout_pso_ != nullptr, packed_cutout_pso_ != nullptr,scene);
        owned_surface_version_=scene?scene->surface_version:UINT64_MAX;
        bounds_.min={FLT_MAX,FLT_MAX,FLT_MAX};bounds_.max={-FLT_MAX,-FLT_MAX,-FLT_MAX};
        cutout_placements_ = std::move(mesh.cutout_placements);
        if (cutout_order_enabled_) {
            cutout_asset_order_ = cutout_placements_;
            std::sort(cutout_asset_order_.begin(), cutout_asset_order_.end(), [&](uintptr_t a, uintptr_t b) {
                return member<uintptr_t>(a, layout_.placement_lod) < member<uintptr_t>(b, layout_.placement_lod);
            });
        }
        if (!mesh.positions.empty() && upload_mesh(mesh)) {
            ++generations_;
            log("native: sun/moon casters generation=%llu placements=%u+%u vertices=%u indices=%u bytes=%u cutout_placements=%u skipped_cutout_placements=%u",
                generations_, pools[0].count, pools[1].count, unsigned(mesh.positions.size()),
                unsigned(mesh.strips.size()), vertices_.SizeInBytes + indices_.SizeInBytes, unsigned(cutout_placements_.size()), mesh.excluded_cutouts);
        }
    }
    if (scene && scenery)
        update_static_casters(*scene, *scenery);
    const auto &d = light.light.Direction;
    const auto &c = light.light.Diffuse;
    if ((!mesh_ && !scene) || !(c.r > 0 || c.g > 0 || c.b > 0) || !(d.x * d.x + d.y * d.y + d.z * d.z > 0))
        return false;
    auto frame_bounds = bounds_;
    if(scene && scenery && !scenery->extend_bounds(*scene,frame_bounds) && !mesh_) return false;
    rigid_worlds_.clear();
    rigid_draws_.clear();
    if (enable_transports && transport_.draw)
        prepare_transports(frame_bounds,scene);
    const auto transport_parts = rigid_draws_.size();
    if (enable_fixed && fixed_enabled_)
        prepare_fixed(light.renderer, frame_bounds,scene);
    const auto fixed_parts = rigid_draws_.size() - transport_parts;
    rigid_assets_.erase(std::remove_if(rigid_assets_.begin(), rigid_assets_.end(),
        [&](const auto &entry) { return entry.seen != renderer_->frame; }), rigid_assets_.end());
    // Static scenery can reuse the exact same depth map when only the camera
    // moved or the light's color changed. The receiver will use the current view.
    const bool draw_cutouts = enable_cutouts && !cutout_placements_.empty();
    const bool fixed_only = reuse_fixed && fixed_parts && !transport_parts && actors.empty() && !draw_cutouts;
    const bool same_light = valid_ && d.x == direction_.x && d.y == direction_.y && d.z == direction_.z;
    const bool same_fixed = same_light && fixed_only &&
        std::equal(rigid_worlds_.begin(), rigid_worlds_.end(), fixed_map_worlds_.begin(), fixed_map_worlds_.end(),
            [](const auto &a, const auto &b) { return !std::memcmp(&a, &b, sizeof a); }) &&
        std::equal(rigid_draws_.begin(), rigid_draws_.end(), fixed_map_draws_.begin(), fixed_map_draws_.end(),
            [](const auto &a, const auto &b) {
                return a.vertices.BufferLocation == b.vertices.BufferLocation && a.vertices.SizeInBytes == b.vertices.SizeInBytes &&
                    a.vertices.StrideInBytes == b.vertices.StrideInBytes && a.count == b.count && a.transform == b.transform;
            });
    if (!scene && same_light && actors.empty() && !previous_actor_ && !draw_cutouts && !previous_cutouts_ &&
        !(near_world_control_ && near_depth_.res && near_origin) &&
        ((rigid_draws_.empty() && !previous_rigid_) || same_fixed)) {
        ++reused_;
        fixed_reuses_ += same_fixed;
        receiver_ready_ = true;
        return false;
    }

    auto &r = *renderer_;
    cutout_draws_.clear();
    if (draw_cutouts) {
        if (wind_)
            wind_->prepare_casters(light.renderer, cutout_placements_);
        const bool packed = packed_sampler &&
            member<uint32_t>(light.renderer, layout_.cutout.packed_mode) == 1;
        prepare_cutouts(packed);
    }
    // The moving part of the merged mesh: this frame's moving matrix as one more rigid world (select skips the same
    // pieces on the same condition).
    const bool moving_merged = static_mesh_ && static_moving_indices_ && scene && scenery && scenery->moving_casters_current(*scene);
    if (moving_merged) {
        moving_slot_ = UINT(rigid_worlds_.size());
        rigid_worlds_.push_back(scene->moving_world);
    }
    const UINT detail_slot = 1 + UINT(rigid_worlds_.size());
    const bool near_world = near_world_control_ && near_depth_.res && near_origin;
    const bool player_detail = !near_world && player_draws && this->player_detail();
    const auto upload = r.upload(256 * (detail_slot + (near_world ? detail_slot : UINT(player_detail))), 256);
    if (!upload.cpu)
        return false;
    projection_ = world_to_shadow(frame_bounds, d);
    // The global map's fitted orthographic camera, independent of the game
    // camera; the focused map below selects LOD around its receiver origin.
    DirectX::XMFLOAT3 light_eye{};
    if(scene) DirectX::XMStoreFloat3(&light_eye,DirectX::XMVector3TransformCoord(DirectX::XMVectorZero(),
        DirectX::XMMatrixInverse(nullptr,DirectX::XMLoadFloat4x4(&projection_))));
    DirectX::XMFLOAT4X4 focus;
    if (player_detail) {
        float radius = player_map_radius;
        focus = focus_world_to_shadow(projection_, {player_origin[0], player_origin[1], player_origin[2]},
            radius, player_map_size, detail_mapping_);
        std::memcpy(upload.cpu + 256 * detail_slot, &focus, sizeof focus);
    }
    const auto write_matrices = [&](const DirectX::XMFLOAT4X4 &projection, UINT slot) {
        std::memcpy(upload.cpu + 256 * slot, &projection, sizeof projection);
        const auto to_light = DirectX::XMLoadFloat4x4(&projection);
        for (UINT i = 0; i < rigid_worlds_.size(); ++i) {
            DirectX::XMFLOAT4X4 matrix;
            DirectX::XMStoreFloat4x4(&matrix, DirectX::XMLoadFloat4x4(&rigid_worlds_[i]) * to_light);
            std::memcpy(upload.cpu + 256 * (slot + i + 1), &matrix, sizeof matrix);
        }
    };
    write_matrices(projection_, 0);
    if (near_world) {
        near_origin_ = {near_origin[0], near_origin[1], near_origin[2]};
        const auto near_projection = focus_world_to_shadow(projection_, near_origin_, 32.f, map_size, detail_mapping_);
        write_matrices(near_projection, detail_slot);
    }
    r.ensure_open();
    auto *list = r.list;
    const auto record_map = [&](Image &map, D3D12_GPU_VIRTUAL_ADDRESS matrices,const DirectX::XMFLOAT4X4 &view_projection,const DirectX::XMFLOAT3 &eye, bool wide_bias = false) {
        r.transition(map.res, map.state, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        const auto dsv = map.dsv_handle(device_);
        list->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        // Our still scenery merged at the registry's full pass: one draw; the scenery renderer draws only the rest.
        const bool merged = static_mesh_ && scene && scenery && scenery->static_casters_current(*scene);
        if(scene && scenery) {
            const SceneryTarget target{map_size,map_size,DXGI_FORMAT_UNKNOWN,DXGI_FORMAT_D32_FLOAT,{},dsv,map.res==depth_.res?3u:4u,merged};
            scenery->render_depth(*scene,target,view_projection,eye,wide_bias);
            list->SetGraphicsRootSignature(r.root);
        }
        const D3D12_VIEWPORT viewport{0, 0, float(map_size), float(map_size), 0, 1};
        const D3D12_RECT rect{0, 0, map_size, map_size};
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &rect);
        list->SetPipelineState(wide_bias ? near_caster_pso_.Get() : caster_pso_.Get());
        list->SetGraphicsRootConstantBufferView(0, matrices);
        if (merged) {
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            list->IASetVertexBuffers(0, 1, &static_vertices_);
            list->IASetIndexBuffer(&static_indices_);
            if (static_still_indices_)
                list->DrawIndexedInstanced(static_still_indices_, 1, 0, 0, 0);
            if (moving_merged) {
                list->SetGraphicsRootConstantBufferView(0, matrices + 256 * (moving_slot_ + 1));
                list->DrawIndexedInstanced(static_moving_indices_, 1, static_still_indices_, 0, 0);
                list->SetGraphicsRootConstantBufferView(0, matrices);
            }
        }
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        if(mesh_) {
            list->IASetVertexBuffers(0, 1, &vertices_); list->IASetIndexBuffer(&indices_);
            list->DrawIndexedInstanced(indices_.SizeInBytes / sizeof(uint32_t), 1, 0, 0, 0);
        }
        if (!rigid_draws_.empty()) {
            UINT transform = UINT(-1);
            for (const auto &part : rigid_draws_) {
                if (transform != part.transform) {
                    transform = part.transform;
                    list->SetGraphicsRootConstantBufferView(0, matrices + 256 * (transform + 1));
                }
                list->IASetVertexBuffers(0, 1, &part.vertices);
                list->DrawInstanced(part.count, 1, 0, 0);
            }
            list->SetGraphicsRootConstantBufferView(0, matrices);
            transport_frames_ += transport_parts != 0;
            transport_parts_ += transport_parts;
            fixed_frames_ += fixed_parts != 0;
            fixed_parts_ += fixed_parts;
        }
        if (!cutout_draws_.empty()) {
            D3D12_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sampler.MaxAnisotropy = 1;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            D3D12_GPU_DESCRIPTOR_HANDLE sampler_tables[2]{};
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            list->IASetVertexBuffers(2, 1, &cutout_worlds_);
            D3D12_CPU_DESCRIPTOR_HANDLE last_texture{};
            ID3D12PipelineState *bound = nullptr;
            for (const auto &draw : cutout_draws_) {
                const bool indexed = draw.indices.BufferLocation != 0;
                auto *pipeline = indexed ? (wide_bias ? near_cutout_pso_.Get() : cutout_pso_.Get()) :
                    (wide_bias ? near_packed_cutout_pso_.Get() : packed_cutout_pso_.Get());
                if (draw.poses) {
                    pipeline = wide_bias ? near_cutout_atlas_pso_.Get() : cutout_atlas_pso_.Get();
                    list->SetGraphicsRootShaderResourceView(7, draw.poses);
                    ++cutout_atlas_draws_;
                    cutout_atlas_parts_ += draw.instances;
                }
                if (pipeline != bound) {
                    list->SetPipelineState(pipeline);
                    auto &table = sampler_tables[indexed];
                    if (!table.ptr) {
                        const auto &source = indexed ? sampler : *packed_sampler;
                        const D3D12_SAMPLER_DESC samplers[]{source, source, source, source};
                        table = r.gpu_sampler_table(samplers, 4);
                    }
                    list->SetGraphicsRootDescriptorTable(5, table);
                    bound = pipeline;
                }
                if (last_texture.ptr != draw.texture.ptr) {
                    const D3D12_CPU_DESCRIPTOR_HANDLE table[]{draw.texture, r.null_srv_2d, r.null_srv_2d, r.null_srv_2d,
                        r.null_srv_cube, r.null_srv_cube, r.null_srv_cube, r.null_srv_cube};
                    list->SetGraphicsRootDescriptorTable(4, r.gpu_srv_table(table, 8));
                    last_texture = draw.texture;
                }
                if (draw.poses)
                    list->IASetVertexBuffers(1, 1, draw.streams + 1);
                else
                    list->IASetVertexBuffers(0, indexed ? 2 : 1, draw.streams);
                if (indexed) {
                    list->IASetIndexBuffer(&draw.indices);
                    list->DrawIndexedInstanced(draw.count, draw.instances, 0, 0, draw.first_instance);
                } else {
                    list->DrawInstanced(draw.count, draw.instances, 0, draw.first_instance);
                    ++packed_cutout_batches_;
                    packed_cutout_parts_ += draw.instances;
                }
                cutout_parts_ += draw.instances;
            }
            cutout_batches_ += cutout_draws_.size();
        }
        if (!actors.empty()) {
            list->SetPipelineState(wide_bias ? near_actor_pso_.Get() : actor_pso_.Get());
            D3D12_CPU_DESCRIPTOR_HANDLE last_texture{};
            D3D12_GPU_DESCRIPTOR_HANDLE sampler_tables[2]{};
            int last_mips = -1;
            bool textured = true;
            const auto record_actors = [&](size_t first, size_t end) {
                for (size_t i = first; i < end; ++i) {
                    const auto &draw = actors[i];
                    // A null-texture body has opaque alpha; use the existing solid caster pipeline.
                    if(textured != bool(draw.texture.ptr)) {
                        textured=bool(draw.texture.ptr);
                        list->SetPipelineState(textured ? (wide_bias ? near_actor_pso_.Get() : actor_pso_.Get()) :
                            (wide_bias ? near_caster_pso_.Get() : caster_pso_.Get()));
                    }
                    if (last_mips != int(draw.mips)) {
                        auto &table = sampler_tables[draw.mips];
                        if (!table.ptr) {
                            D3D12_SAMPLER_DESC sampler{};
                            sampler.Filter = draw.mips ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
                            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
                            sampler.MaxAnisotropy = 1;
                            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
                            sampler.MaxLOD = draw.mips ? D3D12_FLOAT32_MAX : 0.f;
                            const D3D12_SAMPLER_DESC samplers[]{sampler, sampler, sampler, sampler};
                            table = r.gpu_sampler_table(samplers, 4);
                        }
                        list->SetGraphicsRootDescriptorTable(5, table);
                        last_mips = draw.mips;
                    }
                    if (draw.texture.ptr && last_texture.ptr != draw.texture.ptr) {
                        const D3D12_CPU_DESCRIPTOR_HANDLE table[]{draw.texture, r.null_srv_2d, r.null_srv_2d, r.null_srv_2d,
                            r.null_srv_cube, r.null_srv_cube, r.null_srv_cube, r.null_srv_cube};
                        list->SetGraphicsRootDescriptorTable(4, r.gpu_srv_table(table, 8));
                        last_texture = draw.texture;
                    }
                    list->IASetPrimitiveTopology(draw.topology);
                    list->IASetVertexBuffers(0, 2, draw.streams);
                    list->IASetIndexBuffer(&draw.indices);
                    list->DrawIndexedInstanced(draw.count, 1, draw.first, 0, 0);
                }
            };
            record_actors(player_detail ? player_draws : 0, actors.size());
#ifdef XI12_ACTOR_HANDOFF
            if(owned_actor) {
                for(size_t i=player_detail?player_draws:0;i<actors.size();) {
                    const auto actor=actors[i].owned_actor;unsigned count=0;
                    do {++count;++i;} while(i<actors.size() && actors[i].owned_actor==actor);
                    if(actor)owned_actor->shadow_view(actor,map.res==depth_.res?3u:4u,count);
                }
            }
#endif
            if (player_detail) {
                r.transition(detail_depth_.res, detail_depth_.state, D3D12_RESOURCE_STATE_DEPTH_WRITE);
                const auto player_dsv = detail_depth_.dsv_handle(device_);
                list->OMSetRenderTargets(0, nullptr, FALSE, &player_dsv);
                list->ClearDepthStencilView(player_dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
                const D3D12_VIEWPORT player_viewport{0, 0, float(player_map_size), float(player_map_size), 0, 1};
                const D3D12_RECT player_rect{0, 0, player_map_size, player_map_size};
                list->RSSetViewports(1, &player_viewport);
                list->RSSetScissorRects(1, &player_rect);
                list->SetGraphicsRootConstantBufferView(0, matrices + 256 * detail_slot);
                record_actors(0, player_draws);
                r.transition(detail_depth_.res, detail_depth_.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                detail_active_ = true;
                ++detail_passes_;
            }
            ++actor_frames_;
            actor_draws_ += actors.size();
        }
    };
    record_map(depth_, upload.gpu,projection_,light_eye);
    if (near_world) {
        const auto near_projection=focus_world_to_shadow(projection_,near_origin_,32.f,map_size,detail_mapping_);
        record_map(near_depth_, upload.gpu + 256 * detail_slot,near_projection,near_origin_,near_wide_bias_);
        r.transition(near_depth_.res, near_depth_.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        detail_active_ = near_world_active_ = true;
        ++near_world_passes_;
    }
    r.transition(depth_.res, depth_.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    direction_ = d;
    valid_ = true;
    receiver_ready_ = true;
    previous_actor_ = !actors.empty();
    previous_cutouts_ = !cutout_draws_.empty();
    previous_rigid_ = !rigid_draws_.empty();
    if (fixed_only) {
        fixed_map_worlds_.swap(rigid_worlds_);
        fixed_map_draws_.swap(rigid_draws_);
    } else {
        fixed_map_worlds_.clear();
        fixed_map_draws_.clear();
    }
    ++passes_;
    return true;
}

bool DirectionalShadows::receiver_transform(const D3DMATRIX &view, const D3DMATRIX &projection,
    DirectX::XMFLOAT4X4 &view_to_shadow, DirectX::XMFLOAT4X4 &clip_to_shadow, bool use_clip_xyw) const {
    if (!receiver_ready_)
        return false;
    using namespace DirectX;
    XMFLOAT4X4 view_data, projection_data;
    std::memcpy(&view_data, &view, sizeof view_data);
    std::memcpy(&projection_data, &projection, sizeof projection_data);
    const auto view_to_world = XMMatrixInverse(nullptr, XMLoadFloat4x4(&view_data));
    const auto light = view_to_world * XMLoadFloat4x4(&projection_);
    XMStoreFloat4x4(&view_to_shadow, light);
    if (use_clip_xyw) {
        // The admitted terrain shaders project positions whose view-space W
        // is one. Keep X/Y/W and replace the depth column with that constant.
        // This avoids recovering W by subtracting nearly equal far-plane Z/W.
        projection_data._13 = projection_data._23 = projection_data._33 = 0.f;
        projection_data._43 = 1.f;
    }
    XMStoreFloat4x4(&clip_to_shadow, XMMatrixInverse(nullptr, XMLoadFloat4x4(&projection_data)) * light);
    return true;
}

bool DirectionalShadows::uses_zone_light() const {
    // Scenery area zero selects the source that the environment pass supplied.
    // Authored area lights remain on their own direction and ambient. No zone renderer (no player loaded:
    // retire_mesh clears it) is not the zone light; reading through it crashed.
    return zone_renderer_ && layout_.area_state && *reinterpret_cast<const DWORD *>(zone_renderer_ + layout_.area_state) == 0;
}

void DirectionalShadows::bind_receiver() {
    auto &r = *renderer_;
    if (binding_epoch_ != r.epoch) {
        auto detail = player_detail() ? r.srv_cpu.at(detail_depth_.srv) : r.null_srv_2d;
        if (near_world_active_)
            detail = r.srv_cpu.at(near_depth_.srv);
        const D3D12_CPU_DESCRIPTOR_HANDLE sources[]{r.srv_cpu.at(depth_.srv), detail};
        r.list->SetGraphicsRootDescriptorTable(6, r.gpu_srv_table(sources, detail_requested_ ? 2 : 1));
        binding_epoch_ = r.epoch;
    }
}
bool DirectionalShadows::scenery_receiver(DirectX::XMFLOAT4X4 &world_to_shadow, D3D12_CPU_DESCRIPTOR_HANDLE (&textures)[2]) const {
    if (!receiver_ready_) return false;
    world_to_shadow = projection_;
    textures[0] = renderer_->srv_cpu.at(depth_.srv);
    textures[1] = near_world_active_ ? renderer_->srv_cpu.at(near_depth_.srv) : player_detail() ? renderer_->srv_cpu.at(detail_depth_.srv) : renderer_->null_srv_2d;
    return true;
}

void DirectionalShadows::end_frame(bool has_environment) {
    receiver_ready_ = false;
    if (zone_renderer_ && !has_environment)
        retire_mesh();
}

void DirectionalShadows::log_stats(const std::vector<ActorShadowDraw> &actors) const {
    if (ready_)
        log("native: sun/moon caster map generations=%llu passes=%llu exact_direction_reuses=%llu actor_frames=%llu actor_draws=%llu",
            generations_, passes_, reused_, actor_frames_, actor_draws_);
    if (player_detail())
        log("native: sun/moon player detail passes=%llu", detail_passes_);
    if (near_depth_.res)
        log("native: sun/moon near world passes=%llu active=%u origin=(%.4f,%.4f,%.4f)", near_world_passes_,
            unsigned(near_world_active_), near_origin_.x, near_origin_.y, near_origin_.z);
    if (cutout_pso_)
        log("native: sun/moon cutout batches=%llu instanced_parts=%llu", cutout_batches_, cutout_parts_);
    if (packed_cutout_pso_)
        log("native: sun/moon packed cutout batches=%llu instanced_parts=%llu", packed_cutout_batches_, packed_cutout_parts_);
    if (transport_.draw)
        log("native: sun/moon transport frames=%llu opaque_parts=%llu", transport_frames_, transport_parts_);
    if (fixed_enabled_)
        log("native: sun/moon fixed caster frames=%llu opaque_parts=%llu exact_reuses=%llu", fixed_frames_, fixed_parts_, fixed_reuses_);
    if (cutout_atlas_pso_)
        log("native: sun/moon cutout pose atlas draws=%llu parts=%llu uploaded_bytes=%llu",
            cutout_atlas_draws_, cutout_atlas_parts_, cutout_atlas_bytes_);
}


} // namespace xi12::native
