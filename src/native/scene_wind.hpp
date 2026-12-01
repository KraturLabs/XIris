#pragma once

#include "world_casters.hpp"
#include "zone_environment.hpp"
#include <vector>

namespace xi12::native {

// The ordinary scene's wind: the game's own sway update for swaying scenery pieces, run once per frame for every
// loaded piece so a view that the game camera does not look at (the eyes, the parked sun map) sees the same sway.
// The game's per-draw update is skipped for a piece already advanced this frame; pieces that were never drawn get a
// seed from their placement instead of the game's random number. Owned by the device with the scene; the parked
// sun-shadow prototype uses the same instance. Moved unchanged out of DirectionalShadows (step 4, list step 7).
//
// Flat-rule note (accepted limit): the original advances a piece only when it draws it; here every loaded swaying
// piece advances every frame, so a tree that was off screen returns at another point of its sway than in the original.
class SceneWind {
public:
    // Installs the draw-site hook (once) and, when `initialize_new`, the seed hook for pieces never drawn yet.
    // `scene`: the ordinary scene owns the piece list (every loaded swaying piece); otherwise a caller passes its own.
    bool start(Renderer &renderer, const WorldCasterLayout &layout, bool initialize_new, bool scene);
    void stop();
    bool active() const { return active_ == this; }
    bool initializes() const { return initialize_; }
    // The ordinary scene, once per frame: every loaded swaying piece of the current zone.
    void prepare_scene(const ZoneLight &light);
    // The parked sun map: its own caster list, unless the scene already owns the list (then the scene's is used).
    void prepare_casters(uintptr_t renderer, const std::vector<uintptr_t> &placements);
    // The caster list changed (zone change): forget the per-frame state unless the scene owns it.
    void forget_casters();
    void log_stats() const;
    // The true picture adds frames up: while it is held, no piece's sway advances (each keeps the pose it has).
    void hold(bool on) { hold_ = on; }

private:
    void prepare(uintptr_t renderer, const std::vector<uintptr_t> &placements);
    void build_groups();
    void advance_groups(uintptr_t renderer);
    static void __fastcall wind_at_draw(uintptr_t renderer, void *, uintptr_t placement);
    static int __cdecl wind_seed();
    static SceneWind *active_;
    static uintptr_t stock_wind_, stock_wind_seed_;
    static thread_local int seed_override_;

    Renderer *renderer_ = nullptr;
    WorldCasterLayout layout_{};
    WindCasterLayout wind_{};
    std::vector<uintptr_t> prepared_, members_, scene_placements_;
    std::vector<size_t> groups_;
    WorldCasterPools scene_pools_{};
    bool scene_ = false, scene_listed_ = false, initialize_ = false, grouping_ = false, group_audit_ = false;
    bool control_ = true, group_control_ = true, frozen_ = false, hold_ = false;
    uintptr_t renderer_object_ = 0;
    uint64_t frame_ = UINT64_MAX;
    uint64_t frames_ = 0, updates_ = 0, draw_skips_ = 0, initialized_ = 0, calls_ = 0;
    uint64_t group_checks_ = 0, group_mismatches_ = 0;
    double cpu_us_ = 0, qpc_to_us_ = 0;
};

} // namespace xi12::native
