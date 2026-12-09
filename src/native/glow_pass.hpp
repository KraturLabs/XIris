#pragma once
// The full-screen passes a glowing body is drawn with (body_glow.hpp): its picture with its thin holes filled, that made
// smaller, then its glow and the body itself laid over the view.
// The caller transitions the resources and restores the device's own bindings afterwards.
#include "body_glow.hpp"
#include "xiris_outline_api.h"
#include "native.hpp"
#include <DirectXMath.h>
#include <vector>
#include <wrl/client.h>

namespace xi12::native {
class GlowPass {
public:
    bool ready(Renderer &r, DXGI_FORMAT format);   // for a view of this format; built on first use, false when it could not be
    bool outline_ready(Renderer &r, DXGI_FORMAT format);
    void outline(D3D12_CPU_DESCRIPTOR_HANDLE target, DXGI_FORMAT format, UINT width, UINT height,
                 D3D12_CPU_DESCRIPTOR_HANDLE body, ID3D12Resource *depth, DXGI_FORMAT depth_format,
                 const DirectX::XMFLOAT4X4 &projection, const XIrisActorOutline &style, uint8_t alpha);
    // `body` (the body's picture, colour and alpha, 0 where it is not) with the thin holes filled that what is nearer in the
    // view's `depth` leaves in it (grass before its legs) into `target`, the view's size (null `depth`: as it is).
    void fill(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE body, ID3D12Resource *depth,
              DXGI_FORMAT depth_format, unsigned slice, const DirectX::XMFLOAT4X4 &projection);
    // `body` (that filled picture) into `target`.
    void shrink(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE body, UINT body_width, UINT body_height);
    // `count` copies from `whole` (the filled picture), the solid backing from `shrunk`, and then `body` at the body's `alpha`
    // (0x80 whole) over `target`. `term`: the view's sun share, which the copies cover as they cover the picture, or null.
    // `depth`: the view's, the body in it, readable: the copies stay behind what is nearer than the body (null: over
    // everything, as the game lays them).
    void draw(D3D12_CPU_DESCRIPTOR_HANDLE target, const D3D12_CPU_DESCRIPTOR_HANDLE *term, DXGI_FORMAT format, UINT width, UINT height,
              D3D12_CPU_DESCRIPTOR_HANDLE body, D3D12_CPU_DESCRIPTOR_HANDLE whole, D3D12_CPU_DESCRIPTOR_HANDLE shrunk, UINT shrunk_width,
              UINT shrunk_height, ID3D12Resource *depth, DXGI_FORMAT depth_format, unsigned slice, const DirectX::XMFLOAT4X4 &projection,
              const GlowCopy *copies, unsigned count, uint8_t alpha);
    // `body` alone, where it is solid, into `target` (a picture of the view's format and size): no ring, nothing blended.
    void solid(D3D12_CPU_DESCRIPTOR_HANDLE target, DXGI_FORMAT format, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE body);
private:
    struct Constants;
    ID3D12PipelineState *pipeline(const char *entry, DXGI_FORMAT format, bool term);
    void bind(UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE body, D3D12_CPU_DESCRIPTOR_HANDLE shrunk, D3D12_CPU_DESCRIPTOR_HANDLE whole,
              ID3D12Resource *depth, DXGI_FORMAT depth_format, unsigned slice, const Constants &constants);
    Renderer *r_ = nullptr;
    bool failed_ = false;
    bool outline_failed_ = false;
    UINT depth_srv_ = UINT_MAX;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    struct Pipeline { const char *entry; DXGI_FORMAT format; bool term; Microsoft::WRL::ComPtr<ID3D12PipelineState> state; };
    std::vector<Pipeline> pipelines_;   // one per entry point, target format and whether the sun share is bound
};
}
