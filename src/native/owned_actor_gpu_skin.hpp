#pragma once
#include "owned_actor_deformation.hpp"
#include <cstdio>

namespace xi12::native {
// One layout for every part/mirror: position and normal remain separate float3 vertex streams.
struct OwnedActorGpuRange { UINT position=0,normal=0,bytes=0; };
struct OwnedActorGpuMesh {
    Renderer *renderer=nullptr;
    Microsoft::WRL::ComPtr<ID3D12Resource> bind;
    UINT work_offset=0,work_count=0,bytes=0,cloth_bytes=0;
    std::vector<std::array<OwnedActorGpuRange,2>> ranges;
#ifdef XI12_SCENE_DEBUG
    UINT static_bytes=0,parts=0,cloth_parts=0,mirrored_parts=0,mirrored_vertices=0;
#endif
    ~OwnedActorGpuMesh();
};
struct OwnedActorGpuOutput {
    Renderer *renderer=nullptr;
    std::shared_ptr<OwnedActorGpuMesh> mesh;
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
    D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_COMMON;
    ~OwnedActorGpuOutput() { reset(); }
    void reset();
#ifdef XI12_SCENE_DEBUG
    uint64_t publications=0,dispatches=0,palette_bytes=0,frame=0,pose_tick=0;
    struct Audit {
        uint64_t requests=0,frame=0,pose_tick=0,vertices=0,cloth_vertices=0;
        uint64_t position_over=0,normal_over=0,nonfinite=0,nonfinite_mismatch=0;
        double max_position_cm=0,max_normal_error=0;
        bool ready=false;
    } audit;
    void dump(FILE *file) const;
#endif
};
// The root signature/compute PSO belong to the device, not to a body or a view.
class OwnedActorGpuSkin {
public:
    ~OwnedActorGpuSkin();
    bool init(Renderer &renderer);
    bool make_pipeline();   // (again for a developer's file: shader_reload.cpp)
    bool deform(Device &device,OwnedActorAssets &assets,const OwnedActorDeformation &deformation,OwnedActorGpuOutput &output);
#ifdef XI12_SCENE_DEBUG
    uint32_t audit_entity=0;
    void audit(OwnedActorGpuOutput &output,const OwnedActorAssets &assets,const OwnedActorDeformation &deformation);
#endif
private:
    Renderer *r_=nullptr;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
    bool upload_mesh(OwnedActorAssets &assets);
};
}
