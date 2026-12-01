#pragma once
#include "d3d8.hpp"
#include "../../vr/transport.hpp"

namespace xi12::native {
// One current, headset-centered reference traversal. It retains the game's
// actor budget, visibility queries and publication; it is not an owned scene.
class VrCamera {
public:
    ~VrCamera();
    bool init();
    void shutdown();
    void frame(const vr::HostState *);
    void log_stats() const;
    bool room_from_view(D3DMATRIX &) const;
    bool following() const { return followed_; }
    bool valid() const { return view_valid_ && projection_valid_; }
    void options(bool level,bool follow) { level_=level;follow_=follow; }
    const D3DMATRIX &base_view() const { return base_view_; }
    const D3DMATRIX &flat_projection() const { return flat_projection_; }
    const D3DMATRIX &reference_view() const { return reference_view_; }
    const D3DMATRIX &reference_projection() const { return reference_projection_; }
private:
    bool resolve(uintptr_t module);
    using BuildView = D3DMATRIX *(__fastcall *)(uintptr_t);
    using Controller = uintptr_t (__cdecl *)();
    using Projection = D3DMATRIX *(__cdecl *)();
    static D3DMATRIX *__fastcall view_hook(uintptr_t, void *);
    static D3DMATRIX *__cdecl projection_hook();
    static VrCamera *live_;
    void build_view(uintptr_t, D3DMATRIX &);
    void build_projection(D3DMATRIX &);
    uintptr_t sites_[2]{}, originals_[2]{};
    uintptr_t *camera_ = nullptr;
    uint32_t force_offset_ = 0;
    BuildView view_ = nullptr;
    Controller controller_ = nullptr;
    Projection projection_ = nullptr;
    vr::HostState host_{};
    D3DMATRIX room_from_view_{}, base_view_{}, flat_projection_{};
    D3DMATRIX reference_view_{}, reference_projection_{};
    bool enabled_ = false, followed_ = false, level_ = false, follow_ = false;
    bool view_valid_ = false, projection_valid_ = false;
    uint64_t frames_followed_ = 0, view_calls_ = 0, projection_calls_ = 0;
};
}
