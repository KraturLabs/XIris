// The ray-traced sun's pictures beside the world picture (look_sun.hpp).
#include "look_sun.hpp"
#include "xi.hpp"

namespace xi12::native {
// `res` as picture `p`, with its render target views (VR: slice 0, slice 1 and both).
bool LookSunTargets::take(Picture &p, ID3D12Resource *res, DXGI_FORMAT format) {
    drop(p);
    if (!res) return false;
    p.res = res;
    p.state = D3D12_RESOURCE_STATE_COMMON;   // (as the link made them, and as each hand-off leaves them)
    p.rtv = r_->rtv_cpu.alloc();
    for (unsigned i = 0; i < (slices_ == 1 ? 1u : 3u); ++i) {
        D3D12_RENDER_TARGET_VIEW_DESC v{};
        v.Format = format; v.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
        v.Texture2DArray.FirstArraySlice = i == 1 ? 1 : 0; v.Texture2DArray.ArraySize = i == 2 ? 2 : 1;
        UINT &at = i == 0 ? p.rtv : p.slice_rtv[i - 1];
        if (i) at = r_->rtv_cpu.alloc();
        r_->dev->CreateRenderTargetView(p.res.Get(), &v, r_->rtv_cpu.at(at));
    }
    return true;
}

void LookSunTargets::drop(Picture &p) {
    if (p.res) r_->release_later(p.res.Detach());
    if (p.rtv != UINT_MAX) r_->rtv_cpu.release(p.rtv);
    for (UINT v : p.slice_rtv) if (v != UINT_MAX) r_->rtv_cpu.release(v);
    p = {};
}

bool LookSunTargets::begin(const LookLink::Textures &set, UINT width, UINT height, uint64_t frame, bool own, bool lamps,
                           D3D12_CPU_DESCRIPTOR_HANDLE (&targets)[4]) {
    targets[2] = targets[3] = {};
    if (!r_ || !width || !height) return false;
    if (set.generation != generation_ || !term_.res) {   // a new generation's pictures
        release();
        if (!set.sun_term || !set.sun_depth) return false;
        const D3D12_RESOURCE_DESC d = set.sun_term->GetDesc();
        if (d.DepthOrArraySize != slices_ ||
            !take(term_, set.sun_term.Get(), look::sun_format) || !take(depth_, set.sun_depth.Get(), DXGI_FORMAT_R32_FLOAT)) {
            release();
            return false;
        }
        take(surface_, set.sun_surface.Get(), DXGI_FORMAT_R32G32_UINT);
        take(lamps_, set.sun_lamps.Get(), DXGI_FORMAT_R32G32_UINT);
        take(paint_, set.paint.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
        width_ = UINT(d.Width); height_ = d.Height; generation_ = set.generation;
    }
    if (width != width_ || height != height_) return false;
    own = own && surface_.res;   // (without it, this frame has none: today's sun)
    lamps = lamps && own && lamps_.res;
    r_->ensure_open();
    r_->transition(term_.res.Get(), term_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    r_->transition(depth_.res.Get(), depth_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    targets[0] = r_->rtv_cpu.at(term_.rtv);
    targets[1] = r_->rtv_cpu.at(depth_.rtv);
    const float zero[4]{}, nowhere[4]{2, 0, 0, 0};   // (the link's clear values)
    // (VR: both slices at once, through the whole view.)
    r_->list->ClearRenderTargetView(slices_ == 1 ? targets[0] : r_->rtv_cpu.at(rtv_of(term_, kWhole)), zero, 0, nullptr);
    r_->list->ClearRenderTargetView(slices_ == 1 ? targets[1] : r_->rtv_cpu.at(rtv_of(depth_, kWhole)), nowhere, 0, nullptr);
    if (own) {
        r_->transition(surface_.res.Get(), surface_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        targets[2] = r_->rtv_cpu.at(surface_.rtv);
        surface_frame_ = frame;
    }
    if (lamps) {
        r_->transition(lamps_.res.Get(), lamps_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        targets[3] = r_->rtv_cpu.at(lamps_.rtv);
        lamps_frame_ = frame;
        if (paint_.res) {
            r_->transition(paint_.res.Get(), paint_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
            paint_frame_ = frame;
        }
    }
    frame_ = frame;
    return true;
}

bool LookSunTargets::begin_floor(uint64_t frame) {
    if (!floor_.res) {
        Microsoft::WRL::ComPtr<ID3D12Resource> image;
        if (!r_->look_link.effect_floor(generation_, width_, height_, UINT16(slices_), image) ||
            !take(floor_, image.Get(), look::effect_floor_format)) return false;
    }
    r_->transition(floor_.res.Get(), floor_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const float black[4]{};
    r_->list->ClearRenderTargetView(floor_view(slices_ == 1 ? 0 : kWhole), black, 0, nullptr);
    floor_frame_ = frame;
    return true;
}
D3D12_CPU_DESCRIPTOR_HANDLE LookSunTargets::floor_view(unsigned slice) const { return r_->rtv_cpu.at(rtv_of(floor_, slice)); }

void LookSunTargets::slice_targets(unsigned slice, D3D12_CPU_DESCRIPTOR_HANDLE (&targets)[4]) const {
    targets[0] = r_->rtv_cpu.at(rtv_of(term_, slice));
    targets[1] = r_->rtv_cpu.at(rtv_of(depth_, slice));
    targets[2] = own(frame_) ? r_->rtv_cpu.at(rtv_of(surface_, slice)) : D3D12_CPU_DESCRIPTOR_HANDLE{};
    targets[3] = lamps(frame_) ? r_->rtv_cpu.at(rtv_of(lamps_, slice)) : D3D12_CPU_DESCRIPTOR_HANDLE{};
}
void LookSunTargets::views(D3D12_CPU_DESCRIPTOR_HANDLE *targets, unsigned slice) const {
    targets[0] = r_->rtv_cpu.at(rtv_of(term_, slice));
    targets[1] = r_->rtv_cpu.at(rtv_of(depth_, slice));
}
D3D12_CPU_DESCRIPTOR_HANDLE LookSunTargets::lamps_view(unsigned slice) const { return r_->rtv_cpu.at(rtv_of(lamps_, slice)); }
D3D12_CPU_DESCRIPTOR_HANDLE LookSunTargets::paint_view(unsigned slice) const { return r_->rtv_cpu.at(rtv_of(paint_, slice)); }

bool LookSunTargets::hand_over(uint64_t generation, UINT width, UINT height, uint64_t frame) {
    if (!written(frame) || generation != generation_ || width != width_ || height != height_) return false;
    for (Picture *p : {&term_, &depth_, &surface_, &lamps_, &paint_, &floor_})
        if (p->res) r_->transition(p->res.Get(), p->state, D3D12_RESOURCE_STATE_COMMON);
    return true;
}

void LookSunTargets::release() {
    if (!r_) return;
    drop(term_); drop(depth_); drop(surface_); drop(lamps_); drop(paint_); drop(floor_);
    width_ = height_ = 0;
    generation_ = 0;
    frame_ = surface_frame_ = lamps_frame_ = paint_frame_ = floor_frame_ = UINT64_MAX;
}
}
