#pragma once

#include "world_casters.hpp"
#include "zone_environment.hpp"
#include "scene_wind.hpp"
#include <wrl/client.h>

namespace xi12::native {
struct SceneRegistry;
class SceneryRenderer;
class OwnedActorRenderer;

struct ActorShadowDraw {
    D3D12_VERTEX_BUFFER_VIEW streams[2];
    D3D12_INDEX_BUFFER_VIEW indices;
    D3D12_CPU_DESCRIPTOR_HANDLE texture;
    D3D12_PRIMITIVE_TOPOLOGY topology;
    UINT first, count;
    bool mips;
    uintptr_t owned_actor = 0;
};

class DirectionalShadows {
public:
    bool init(Device &device, Renderer &renderer, const WorldCasterLayout &layout, bool actor_caster, bool cutout_casters,
        const TransportCasterLayout &transport);
    void shutdown();
    // Returns true when the shadow pass replaced the command list's draw state.
    bool record(const ZoneLight &light, const std::vector<ActorShadowDraw> &actors, bool enable_cutouts,
        bool enable_transports, bool enable_fixed, bool reuse_fixed, const D3D12_SAMPLER_DESC *packed_sampler,
        size_t player_draws, const float *player_origin, const float *near_origin,const SceneRegistry *scene=nullptr,SceneryRenderer *scenery=nullptr,OwnedActorRenderer *owned_actor=nullptr);
    // The sun map's swaying casters use the scene's wind (one update per frame for every view).
    void set_wind(SceneWind *wind) { wind_ = wind; }
    bool actor_caster() const { return actor_pso_ != nullptr; }
    bool actor_active() const { return receiver_ready_ && actor_caster(); }
    bool packed_cutouts() const { return packed_cutout_pso_ != nullptr; }
    bool drew_cutouts() const { return previous_cutouts_; }
    bool receiver_transform(const D3DMATRIX &view, const D3DMATRIX &projection,
        DirectX::XMFLOAT4X4 &view_to_shadow, DirectX::XMFLOAT4X4 &clip_to_shadow, bool use_clip_xyw) const;
    bool uses_zone_light() const;
    bool player_detail() const { return detail_depth_.res != nullptr; }
    bool detail_active() const { return detail_active_; }
    bool near_world_active() const { return near_world_active_; }
    const std::array<float, 4> &detail_mapping() const { return detail_mapping_; }
    void bind_receiver();
    void invalidate_receiver() { binding_epoch_=UINT64_MAX; }
    bool scenery_receiver(DirectX::XMFLOAT4X4 &world_to_shadow, D3D12_CPU_DESCRIPTOR_HANDLE (&textures)[2]) const;
    void end_frame(bool has_environment);
    void log_stats(const std::vector<ActorShadowDraw> &actors) const;
    // Our still scenery as one merged mesh in both sun maps (false: piece by piece, the comparison path).
    void set_static_casters(bool active) { static_control_ = active; }
    // Moving-zone pieces in that mesh too, in the moving pool's space (false: piece by piece, the comparison path).
    void set_moving_casters(bool active) { if (moving_control_ != active) { moving_control_ = active; static_built_ = false; } }   // rebuilt next frame
    unsigned static_pieces() const { return static_mesh_ ? static_pieces_ : 0; }

private:
    bool upload_mesh(const CasterMesh &mesh);
    void prepare_cutouts(bool packed_cutouts);
    struct CutoutPoseAsset {
        uintptr_t asset, groups;
        uint32_t group_count;
        uint32_t poses = 0;
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
        std::vector<std::pair<uintptr_t, UINT64>> parts;
    };
    const CutoutPoseAsset *cutout_pose_asset(uintptr_t asset);
    void add_cutout_draws(uintptr_t asset, unsigned pose, UINT first, UINT instances, const CutoutPoseAsset *atlas);
    void retire_mesh();
    void update_static_casters(const SceneRegistry &scene, SceneryRenderer &scenery);
    void retire_static_casters();
    struct RigidPart {
        Microsoft::WRL::ComPtr<VertexBuffer8> buffer;
        UINT count;
    };
    struct RigidAsset {
        uintptr_t asset, groups;
        UINT stride;
        uint64_t seen;
        CasterBounds bounds;
        std::vector<RigidPart> parts;
    };
    struct RigidDraw {
        D3D12_VERTEX_BUFFER_VIEW vertices;
        UINT count, transform;
    };
    RigidAsset read_rigid_asset(uintptr_t asset, uintptr_t groups) const;
    bool append_rigid(uintptr_t asset, const DirectX::XMFLOAT4X4 &world, DirectX::XMVECTOR &lower, DirectX::XMVECTOR &upper);
    void prepare_transports(CasterBounds &bounds,const SceneRegistry *owned);
    void prepare_fixed(uintptr_t renderer, CasterBounds &bounds,const SceneRegistry *owned);
    struct CutoutDraw {
        D3D12_VERTEX_BUFFER_VIEW streams[2];
        D3D12_INDEX_BUFFER_VIEW indices;
        D3D12_CPU_DESCRIPTOR_HANDLE texture;
        UINT count, first_instance, instances;
        D3D12_GPU_VIRTUAL_ADDRESS poses = 0;
    };
    Device *device_ = nullptr;
    Renderer *renderer_ = nullptr;
    WorldCasterLayout layout_{};
    TransportCasterLayout transport_{};
    uintptr_t zone_renderer_ = 0;
    WorldCasterPools pools_{};
    CasterBounds bounds_{};
    Image depth_, detail_depth_;
    bool detail_requested_ = false, detail_active_ = false;
    std::array<float, 4> detail_mapping_{};
    uint64_t detail_passes_ = 0;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> caster_pso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> actor_pso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> cutout_pso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> packed_cutout_pso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> near_caster_pso_, near_actor_pso_, near_cutout_pso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> near_packed_cutout_pso_, near_cutout_atlas_pso_;
    Microsoft::WRL::ComPtr<ID3D12Resource> mesh_;
    D3D12_VERTEX_BUFFER_VIEW vertices_{};
    D3D12_INDEX_BUFFER_VIEW indices_{};
    D3D12_VERTEX_BUFFER_VIEW cutout_worlds_{};
    std::vector<uintptr_t> cutout_placements_;
    std::vector<CutoutInstance> cutout_instances_;
    std::vector<CutoutDraw> cutout_draws_;
    std::vector<RigidAsset> rigid_assets_;
    std::vector<DirectX::XMFLOAT4X4> rigid_worlds_;
    std::vector<RigidDraw> rigid_draws_;
    std::vector<DirectX::XMFLOAT4X4> fixed_map_worlds_;
    std::vector<RigidDraw> fixed_map_draws_;
    DirectX::XMFLOAT4X4 projection_{};
    D3DVECTOR direction_{};
    uint64_t generations_ = 0, passes_ = 0, reused_ = 0;
    uint64_t owned_surface_version_=UINT64_MAX;
    // Our still scenery merged at the registry's full pass (SceneryRenderer::collect_static_casters).
    Microsoft::WRL::ComPtr<ID3D12Resource> static_mesh_;
    D3D12_VERTEX_BUFFER_VIEW static_vertices_{};
    D3D12_INDEX_BUFFER_VIEW static_indices_{};
    const SceneRegistry *static_scene_ = nullptr;
    uint64_t static_epoch_ = UINT64_MAX, static_passes_ = UINT64_MAX, static_generations_ = 0;
    unsigned static_pieces_ = 0;
    // Index counts of the merged mesh's two parts: still pieces in world space, then moving-zone pieces in the moving
    // pool's own space (drawn with this frame's moving matrix in slot moving_slot_ of the map's matrices).
    UINT static_still_indices_ = 0, static_moving_indices_ = 0, moving_slot_ = 0;
    unsigned static_moving_pieces_ = 0;
    bool static_control_ = true, static_built_ = false, moving_control_ = true;
    uint64_t binding_epoch_ = 0;
    uint64_t actor_frames_ = 0, actor_draws_ = 0;
    uint64_t cutout_batches_ = 0, cutout_parts_ = 0;
    uint64_t packed_cutout_batches_ = 0, packed_cutout_parts_ = 0;
    uint64_t transport_frames_ = 0, transport_parts_ = 0;
    uint64_t fixed_frames_ = 0, fixed_parts_ = 0, fixed_reuses_ = 0;
    bool fixed_enabled_ = false;
    bool ready_ = false, valid_ = false, receiver_ready_ = false, previous_actor_ = false;
    bool previous_cutouts_ = false, previous_rigid_ = false;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> cutout_atlas_pso_;
    std::vector<CutoutPoseAsset> cutout_atlases_;
    std::vector<uintptr_t> cutout_asset_order_;
    uint64_t cutout_atlas_draws_ = 0, cutout_atlas_parts_ = 0, cutout_atlas_bytes_ = 0;
    bool cutout_atlas_control_ = true;
    bool cutout_order_enabled_ = false, cutout_order_control_ = true;
    SceneWind *wind_ = nullptr;
    Image near_depth_;
    bool near_world_control_ = true, near_world_active_ = false, near_wide_bias_ = true;
    DirectX::XMFLOAT3 near_origin_{};
    uint64_t near_world_passes_ = 0;
};

} // namespace xi12::native
