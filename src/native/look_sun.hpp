#pragma once
// the pictures our scenery writes beside the
// world picture while the ray-traced sun is on: the sun term (the share of each pixel's final colour the celestial light
// gave it) and our scenery's depth where it wrote it; with our own sun light also its surface (the
// exact clip w and the true face normal the helper's ray starts from). Cleared before our scenery each frame; characters drawn after it
// write theirs too. They are the look helper's shared
// textures themselves (look_protocol.hpp version 29: drawn in place, a slice per view), handed over at the cut, where
// the sun pass reads them (no copy is made).
#include "native.hpp"
#include "look_link.hpp"
#include <wrl/client.h>

namespace xi12::native {
class LookSunTargets {
public:
    // `slices` 2: VR's two eyes, each picture one texture of two slices (look_eyes.inl): a slice per eye for the draws
    // into one eye, the whole for the game's draws into both at once; 1: the flat view's.
    void init(Renderer &r, unsigned slices = 1) { r_ = &r; if (slices != slices_) { release(); slices_ = slices; } }
    // `set`'s sun pictures (the helper's generation, when they are this size with this many slices), cleared (term 0,
    // depth 2: never a match) and left as render targets for this frame's scenery; `targets` gets their views. With
    // `own` (our own sun light) also the surface picture, not cleared (every unmarked writer of our depth writes it too,
    // so the helper never reads a pixel of it from another frame), as targets[2]. False: none this frame (the generation
    // has no such pictures yet).
    // With `lamps` (lamps and torches as our own lights, only with `own`) also the lamp surface, kept the same way, as
    // targets[3].
    bool begin(const LookLink::Textures &set, UINT width, UINT height, uint64_t frame, bool own, bool lamps,
               D3D12_CPU_DESCRIPTOR_HANDLE (&targets)[4]);
    // After begin: slice `slice`'s four views (VR), [2] and [3] null when the frame has no surface or lamp surface.
    void slice_targets(unsigned slice, D3D12_CPU_DESCRIPTOR_HANDLE (&targets)[4]) const;
    // This frame's scenery writes the surface picture too (begin with `own`).
    bool own(uint64_t frame) const { return surface_frame_ == frame && surface_.res; }
    // ... and the lamp surface (begin with `lamps`).
    bool lamps(uint64_t frame) const { return lamps_frame_ == frame && lamps_.res; }
    // ... and each pixel's own colour as layered (with `lamps`: LookLink::Textures::paint), not cleared either.
    bool paint(uint64_t frame) const { return paint_frame_ == frame && paint_.res; }
    D3D12_CPU_DESCRIPTOR_HANDLE paint_view(unsigned slice = 0) const;
    // Our scenery wrote them this frame (begin, then the draw).
    bool written(uint64_t frame) const { return frame_ == frame && term_.res; }
    // Begun this frame and not yet handed over at the cut: later draws of this frame (characters) may still write
    // them, at their size, through `views`.
    bool drawable(uint64_t frame) const {
        return written(frame) && term_.state == D3D12_RESOURCE_STATE_RENDER_TARGET && depth_.state == D3D12_RESOURCE_STATE_RENDER_TARGET;
    }
    UINT width() const { return width_; }
    UINT height() const { return height_; }
    // (`slice`: VR's eye; kWhole: both eyes' slices at once, for a draw into both eyes.)
    static constexpr unsigned kWhole = 2;
    void views(D3D12_CPU_DESCRIPTOR_HANDLE *targets, unsigned slice = 0) const;
    // From the first reverse subtraction onwards the effects also draw on black.
    bool begin_floor(uint64_t frame);
    bool floor_active(uint64_t frame) const { return floor_frame_ == frame; }
    ID3D12Resource *floor_texture() const { return floor_.res.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE floor_view(unsigned slice = 0) const;
    // The lamp surface's view, in a frame that has it (lamps()): a character's draw writes it as a fourth target.
    D3D12_CPU_DESCRIPTOR_HANDLE lamps_view(unsigned slice = 0) const;
    unsigned slices() const { return slices_; }
    // The term and depth pictures themselves (VR's eye command list references them: look_eyes.inl).
    ID3D12Resource *term() const { return term_.res.Get(); }
    ID3D12Resource *depth() const { return depth_.res.Get(); }
    // At the cut: true when our scenery wrote them this frame and they are generation `generation`'s at this size; then
    // they go to COMMON for the helper's job (every slice at once).
    bool hand_over(uint64_t generation, UINT width, UINT height, uint64_t frame);
    void release();
#ifdef XI12_SHADER_RELOAD
    // The inspector (material_inspect.cpp), just before the cut: this frame's surface, lamp surface and our depth, readable
    // (`readable`) and then as they were. False: this frame's scenery wrote no surface.
    bool inspect(uint64_t frame, bool readable, ID3D12Resource *(&out)[3]) {
        if (slices_ != 1 || !drawn_own(frame, readable)) return false;
        Picture *const all[3]{&surface_, &lamps_, &depth_};
        for (unsigned i = 0; i < 3; ++i) {
            out[i] = i == 1 && !lamps(frame) ? nullptr : all[i]->res.Get();
            if (out[i]) r_->transition(out[i], all[i]->state, readable ? D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE : D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        return true;
    }
#endif
private:
#ifdef XI12_SHADER_RELOAD
    bool drawn_own(uint64_t frame, bool readable) const { return own(frame) && (!readable || drawable(frame)); }
#endif
    struct Picture {
        Microsoft::WRL::ComPtr<ID3D12Resource> res;
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
        UINT rtv = UINT_MAX;             // the texture (one slice), or VR's slice 0
        UINT slice_rtv[2]{UINT_MAX, UINT_MAX};   // VR: slice 1's, and both slices'
    };
    UINT rtv_of(const Picture &p, unsigned slice) const { return slice == 0 ? p.rtv : p.slice_rtv[slice - 1]; }
    bool take(Picture &p, ID3D12Resource *res, DXGI_FORMAT format);
    void drop(Picture &p);
    Renderer *r_ = nullptr;
    unsigned slices_ = 1;
    Picture term_, depth_, surface_, lamps_, paint_, floor_;
    UINT width_ = 0, height_ = 0;
    uint64_t generation_ = 0;   // whose pictures these are
    uint64_t frame_ = UINT64_MAX, surface_frame_ = UINT64_MAX, lamps_frame_ = UINT64_MAX, paint_frame_ = UINT64_MAX, floor_frame_ = UINT64_MAX;
};
}
