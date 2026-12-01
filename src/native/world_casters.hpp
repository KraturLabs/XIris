#pragma once

#include "client_discovery.hpp"
#include "native.hpp"
#include <DirectXMath.h>
#include <array>

namespace xi12::native {
struct SceneRegistry;

struct CasterBounds {
    DirectX::XMFLOAT3 min{}, max{};
};

struct CasterMesh {
    std::vector<DirectX::XMFLOAT3> positions;
    std::vector<uint32_t> strips;
    CasterBounds bounds;
    uint32_t excluded_cutouts = 0;
    std::vector<uintptr_t> cutout_placements;

    void append_strip(const void *vertices, uint32_t count, uint32_t stride, const D3DMATRIX &world);
};

struct WorldCasterPool {
    uintptr_t placements = 0;
    uint32_t count = 0;
    bool operator==(const WorldCasterPool &other) const {
        return placements == other.placements && count == other.count;
    }
};

// The captured pool is an owned mesh generation. No game buffer or placement
// pointer is needed by the GPU after collection.
using WorldCasterPools = std::array<WorldCasterPool, 2>;
WorldCasterPools world_caster_pools(uintptr_t renderer, const WorldCasterLayout &layout);
CasterMesh collect_world_casters(const WorldCasterPools &pools, const WorldCasterLayout &layout, bool cutouts, bool packed_cutouts,const SceneRegistry *owned=nullptr);

struct CutoutInstance {
    uintptr_t asset, world;
    unsigned pose;
};

void gather_cutout_instances(const std::vector<uintptr_t> &placements, const WorldCasterLayout &layout,
    bool packed_cutouts, std::vector<CutoutInstance> &instances, bool sort_by_pose = true);

// D3D directional lights carry the direction of travel. Fit the entire caster
// volume in light space, including its depth along low-elevation rays.
DirectX::XMFLOAT4X4 world_to_shadow(const CasterBounds &bounds, const D3DVECTOR &direction);
DirectX::XMFLOAT4X4 focus_world_to_shadow(const DirectX::XMFLOAT4X4 &global, const DirectX::XMFLOAT3 &origin,
    float radius, uint32_t resolution, std::array<float, 4> &mapping);

} // namespace xi12::native
