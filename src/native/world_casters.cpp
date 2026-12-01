#include "world_casters.hpp"
#include "scene_registry.hpp"
#include <cfloat>
#include <cmath>
#include <tuple>

namespace xi12::native {
using namespace DirectX;

namespace {
template <class T> T read(uintptr_t address) {
    T result;
    std::memcpy(&result, reinterpret_cast<const void *>(address), sizeof result);
    return result;
}

XMMATRIX matrix(const D3DMATRIX &world) {
    XMFLOAT4X4 data;
    std::memcpy(&data, &world, sizeof data);
    return XMLoadFloat4x4(&data);
}
}

void CasterMesh::append_strip(const void *vertices, uint32_t count, uint32_t stride, const D3DMATRIX &world) {
    const auto transform = matrix(world);
    const auto *data = static_cast<const uint8_t *>(vertices);
    const auto first = uint32_t(positions.size());
    XMVECTOR lower = first ? XMLoadFloat3(&bounds.min) : XMVectorReplicate(FLT_MAX);
    XMVECTOR upper = first ? XMLoadFloat3(&bounds.max) : XMVectorReplicate(-FLT_MAX);
    if (first)
        strips.push_back(UINT32_MAX);
    for (uint32_t i = 0; i < count; ++i, data += stride) {
        XMFLOAT3 local;
        std::memcpy(&local, data, sizeof local);
        const auto point = XMVector3Transform(XMLoadFloat3(&local), transform);
        lower = XMVectorMin(lower, point);
        upper = XMVectorMax(upper, point);
        positions.emplace_back();
        XMStoreFloat3(&positions.back(), point);
        strips.push_back(first + i);
    }
    XMStoreFloat3(&bounds.min, lower);
    XMStoreFloat3(&bounds.max, upper);
}

WorldCasterPools world_caster_pools(uintptr_t renderer, const WorldCasterLayout &layout) {
    WorldCasterPools result{};
    for (auto &pool : result) {
        const auto mode = read<uint32_t>(renderer + layout.pool_mode);
        // Mode 3 can render with a different parent transform (reflections).
        if (mode && mode != 3) {
            pool.placements = read<uintptr_t>(renderer + layout.pool_data);
            pool.count = read<uint32_t>(renderer + layout.pool_count);
        }
        renderer += layout.pool_step;
    }
    return result;
}

CasterMesh collect_world_casters(const WorldCasterPools &pools, const WorldCasterLayout &layout, bool cutouts, bool packed_cutouts,const SceneRegistry *owned) {
    CasterMesh mesh;
    for (const auto &pool : pools) {
        auto placement = pool.placements;
        for (uint32_t i = 0; i < pool.count; ++i, placement += layout.placement_step) {
            if(owned) if(const auto object=owned->placement_object(placement);object && owned_scenery_geometry(*object)) continue;
            if (read<uint8_t>(placement + layout.placement_active) <= 1)
                continue;
            const auto asset = read<uintptr_t>(placement + layout.placement_lod);
            if (read<int16_t>(placement + layout.placement_alpha_mode) == 1) {
                const auto kind = cutouts && asset ? read<uint32_t>(asset + layout.cutout.asset_kind) : 0;
                if ((kind == 2 && read<uint32_t>(asset + layout.asset_topology) == D3DPT_TRIANGLELIST) ||
                    (packed_cutouts && kind == 3 && read<uint32_t>(asset + layout.asset_topology) == D3DPT_TRIANGLESTRIP))
                    mesh.cutout_placements.push_back(placement);
                else
                    ++mesh.excluded_cutouts;
                continue;
            }
            if (!asset || read<uint32_t>(asset + layout.asset_topology) != D3DPT_TRIANGLESTRIP)
                continue;
            const auto stride = read<uint32_t>(asset + layout.asset_stride);
            if (stride < sizeof(XMFLOAT3))
                continue;
            const auto world = read<D3DMATRIX>(placement + layout.placement_world);
            const auto groups = read<uint32_t>(asset + layout.asset_group_count);
            auto group = read<uintptr_t>(asset + layout.asset_groups);
            for (uint32_t j = 0; j < groups; ++j, group += layout.group_step) {
                const auto count = read<uint32_t>(group);
                auto part = read<uintptr_t>(group + sizeof(uint32_t));
                for (uint32_t k = 0; k < count; ++k, part += layout.mesh_step) {
                    if (read<int16_t>(part + layout.mesh_blend) != 0)
                        continue;
                    auto *buffer = read<IDirect3DVertexBuffer8 *>(part + layout.mesh_buffer);
                    const auto triangles = read<uint32_t>(part + layout.mesh_triangles);
                    if (!buffer || !triangles)
                        continue;
                    D3DVERTEXBUFFER_DESC desc;
                    if (FAILED(buffer->GetDesc(&desc)) || (desc.Usage & D3DUSAGE_DYNAMIC) ||
                        uint64_t(desc.Size) != (uint64_t(triangles) + 2) * stride)
                        continue;
                    BYTE *vertices;
                    if (SUCCEEDED(buffer->Lock(0, desc.Size, &vertices, D3DLOCK_READONLY))) {
                        mesh.append_strip(vertices, triangles + 2, stride, world);
                        buffer->Unlock();
                    }
                }
            }
        }
    }
    if (!mesh.cutout_placements.empty() && !mesh.positions.empty()) {
        auto lower = XMLoadFloat3(&mesh.bounds.min);
        auto upper = XMLoadFloat3(&mesh.bounds.max);
        for (const auto placement : mesh.cutout_placements) {
            for (const auto &point : read<std::array<XMFLOAT3, 8>>(placement + layout.cutout.placement_bounds)) {
                lower = XMVectorMin(lower, XMLoadFloat3(&point));
                upper = XMVectorMax(upper, XMLoadFloat3(&point));
            }
        }
        XMStoreFloat3(&mesh.bounds.min, lower);
        XMStoreFloat3(&mesh.bounds.max, upper);
    }
    return mesh;
}

void gather_cutout_instances(const std::vector<uintptr_t> &placements, const WorldCasterLayout &layout,
    bool packed_cutouts, std::vector<CutoutInstance> &instances, bool sort_by_pose) {
    instances.clear();
    instances.reserve(placements.size());
    const auto &c = layout.cutout;
    const auto pose_limit = (c.mesh_attributes - c.mesh_pose_buffers) / sizeof(uint32_t);
    for (const auto placement : placements) {
        if (read<uint8_t>(placement + layout.placement_active) <= 1)
            continue;
        const auto asset = read<uintptr_t>(placement + layout.placement_lod);
        if (!asset)
            continue;
        const auto kind = read<uint32_t>(asset + c.asset_kind);
        const auto topology = read<uint32_t>(asset + layout.asset_topology);
        if (packed_cutouts && kind == 3 && topology == D3DPT_TRIANGLESTRIP) {
            instances.push_back({asset, placement + layout.placement_world, 0});
            continue;
        }
        if (kind != 2 || topology != D3DPT_TRIANGLELIST)
            continue;
        const double pose = double(read<float>(asset + c.asset_pose_count)) * read<float>(placement + c.placement_phase);
        if (pose >= 0 && pose < pose_limit)
            instances.push_back({asset, placement + layout.placement_world, unsigned(pose)});
    }
    if (sort_by_pose)
        std::sort(instances.begin(), instances.end(), [](const auto &a, const auto &b) {
            return std::tie(a.asset, a.pose) < std::tie(b.asset, b.pose);
        });
}

XMFLOAT4X4 world_to_shadow(const CasterBounds &bounds, const D3DVECTOR &direction) {
    const auto ray = XMVector3Normalize(XMVectorSet(direction.x, direction.y, direction.z, 0));
    // The celestial arc crosses the vertical axis. Anchor its map axes to
    // world Z so the grid keeps the same orientation across noon.
    const auto up = std::abs(XMVectorGetZ(ray)) > 0.95f ? XMVectorSet(0, 1, 0, 0) : XMVectorSet(0, 0, 1, 0);
    const auto view = XMMatrixLookToLH(XMVectorZero(), ray, up);
    XMVECTOR lower = XMVectorReplicate(FLT_MAX), upper = XMVectorReplicate(-FLT_MAX);
    for (unsigned i = 0; i != 8; ++i) {
        const auto p = XMVectorSet(i & 1 ? bounds.max.x : bounds.min.x, i & 2 ? bounds.max.y : bounds.min.y,
            i & 4 ? bounds.max.z : bounds.min.z, 1);
        const auto light = XMVector3Transform(p, view);
        lower = XMVectorMin(lower, light);
        upper = XMVectorMax(upper, light);
    }
    constexpr float margin = 1.f;
    const auto proj = XMMatrixOrthographicOffCenterLH(XMVectorGetX(lower) - margin, XMVectorGetX(upper) + margin,
        XMVectorGetY(lower) - margin, XMVectorGetY(upper) + margin, XMVectorGetZ(lower) - margin, XMVectorGetZ(upper) + margin);
    XMFLOAT4X4 result;
    XMStoreFloat4x4(&result, view * proj);
    return result;
}

XMFLOAT4X4 focus_world_to_shadow(const XMFLOAT4X4 &global, const XMFLOAT3 &origin,
    float radius, uint32_t resolution, std::array<float, 4> &mapping) {
    const auto base = XMLoadFloat4x4(&global);
    const auto projected = XMVector3Transform(XMLoadFloat3(&origin), base);
    const float texel = 2.f * radius / resolution;
    for (unsigned axis = 0; axis < 2; ++axis) {
        const float scale = std::hypot(global.m[0][axis], global.m[1][axis], global.m[2][axis]);
        const float offset = global.m[3][axis];
        const float center = (XMVectorGetByIndex(projected, axis) - offset) / scale;
        const float snapped = std::round(center / texel) * texel;
        mapping[axis] = 1.f / (radius * scale);
        mapping[axis + 2] = -offset * mapping[axis] - snapped / radius;
    }
    XMFLOAT4X4 result;
    // Tighten XY around the player in the same light space. Keep the full
    // zone's depth range so the shadow can reach any receiver down the ray.
    XMStoreFloat4x4(&result, base * XMMatrixScaling(mapping[0], mapping[1], 1.f) *
        XMMatrixTranslation(mapping[2], mapping[3], 0.f));
    return result;
}

} // namespace xi12::native
