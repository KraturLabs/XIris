#pragma once
#include "owned_actor_assets.hpp"
#include "../scene/mesh.hpp"

namespace xi12::native {
struct OwnedDeformedPart {
    std::array<std::vector<float>, 2> positions, normals;
};
struct OwnedActorDeformation {
    std::vector<OwnedDeformedPart> parts;
    std::shared_ptr<const scene::PoseData> gpu_pose; // the exact publication; cloth vectors above remain CPU-owned
    uint64_t frame = 0, pose_tick = UINT64_MAX, assets_owner = 0, assets_revision = 0;
};
// One world-space deformation can feed all views of a given pose.
// Cloth parts take their vertices from `cloth` (one state a cloth part, in
// part order). Without it they are left empty, which is not drawable.
std::shared_ptr<OwnedActorDeformation> deform_owned_actor(const OwnedActorAssets &assets,
                                                        const scene::PoseData &pose,
                                                        const std::vector<scene::ClothState> *cloth = nullptr,
                                                        bool gpu_skin = false);
#ifdef XI12_SCENE_DEBUG
struct OwnedActorDisplacement {
    uint64_t vertices = 0, over_one_cm = 0;
    double max = 0, rms = 0; // World units; the default VR convention is one unit/metre.
};
struct OwnedActorParity {
    uint64_t samples = 0, over_one_cm = 0; // samples whose worst vertex exceeds 1 cm
    double max_cm = 0, last_cm = 0, max_matrix_error = 0;
    double rejoin_first_cm = -1; // first native visit after the latest rejoin
    bool rejoin_pending = false;
    // The previous sample's two poses (ours and the game's palette): a sample over 1 cm is also compared one sample
    // apart both ways, to tell a pose one tick late or early from a pose that is wrong.
    std::vector<float> previous_ours, previous_native;
};
OwnedActorDisplacement measure_owned_actor_displacement(const OwnedActorAssets &assets,
    const scene::PoseData &a, const scene::PoseData &b);
#endif
}
