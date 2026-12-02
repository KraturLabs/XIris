#pragma once
// the two full-screen passes of our own.
//  - window: the world picture resized to the window image W (an exact copy at 1:1, bilinear like the game's copy, or a
//    sharp Catmull-Rom filter widened by the ratio when shrinking), with the names layer laid over it (premultiplied).
//  - depth: the world depth point-resampled into the names depth at the window's size.
// The caller transitions the resources and restores the device's own bindings afterwards.
#include "native.hpp"
#include <wrl/client.h>

namespace xi12::native {
class LookPasses {
public:
    bool init(Renderer &r);
    bool ready() const { return window_pso_ != nullptr; }
    // Frame generation's names in a made frame: each name's rectangle in the names layer and where the made frame moves it.
    struct MovedNames {
        static constexpr unsigned kMost = 64;
        float rect[kMost][4];    // x0, y0, x1, y1: window pixels (the names layer's)
        float shift[kMost][4];   // x, y, 0, 0
        unsigned count = 0;      // (not in the shader's buffer: a constant)
    };
    // Cel shading (outlines and flat tones): the world's depth as a texture, its size, the lines' weight (0 to 1), their width in
    // pixels of a 1080-line window, the fold lines' strength, the distance lines
    // thin out from (0: never), and the camera projection's _43, _34 and _33 (zeros: not known, no thinning).
    // cel, cel_bands: the flat tones' strength (0: none) and how many; it reads the same depth.
    struct Outline { D3D12_CPU_DESCRIPTOR_HANDLE depth; UINT depth_width, depth_height; float strength, width, detail, fade;
                     float depth_map[3]; float cel, cel_bands;
                     // The motion pass's kind picture (the depth's size), when this frame has one: a character's outline
                     // keeps its full width whatever is behind it.
                     D3D12_CPU_DESCRIPTOR_HANDLE kind; bool has_kind;
                     // A made frame of frame generation: its share of the way back to the frame before, and the motion
                     // picture (the depth's size) that moves the real frame's depth back with it. 0: a real frame.
                     D3D12_CPU_DESCRIPTOR_HANDLE motion; float share; };
    // layers: frame generation's two interface layers (the window's size; the window image black and white under the
    // game's interface), laid over the result as black + (white - black) x result. moved: a made frame's names, each taken
    // from its rectangle to where it is moved (and none left where it was).
    void window(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE world,
                UINT world_width, UINT world_height, const D3D12_CPU_DESCRIPTOR_HANDLE *names, bool sharp,
                const float *tint = nullptr, float sharpen = 0.f,   // sharpen: after DLSS, 0 to 1 (1:1 only)
                const D3D12_CPU_DESCRIPTOR_HANDLE *layers = nullptr, const MovedNames *moved = nullptr,
                const Outline *outline = nullptr);
    // DLSS's effects mask into `target` (R8): where `after` differs from `before` (both the world picture's size), times `gain`.
    bool mask(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE after,
              D3D12_CPU_DESCRIPTOR_HANDLE before, float gain);
    void depth(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE world_depth,
               UINT world_width, UINT world_height);
    // Frame generation's interface into `target` (a made frame at the window's size): `finished`, the frame as it goes to
    // the screen, wherever it differs from `copied` (the window image the game copied under its interface) by more than
    // `step` (0 to 1, the largest channel); elsewhere `target` is kept.
    bool lay_interface(D3D12_CPU_DESCRIPTOR_HANDLE target, UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE finished,
                   D3D12_CPU_DESCRIPTOR_HANDLE copied, float step);
private:
    void bind(UINT width, UINT height, D3D12_CPU_DESCRIPTOR_HANDLE first, D3D12_CPU_DESCRIPTOR_HANDLE second, const float *constants,
              const D3D12_CPU_DESCRIPTOR_HANDLE *more = nullptr,   // more: t2 and t3 (else nothing bound there)
              const MovedNames *moved = nullptr,                   // b1 (else zeros)
              const D3D12_CPU_DESCRIPTOR_HANDLE *depth = nullptr,  // t4: Cel Shading's depth (else nothing bound there)
              const D3D12_CPU_DESCRIPTOR_HANDLE *kind = nullptr,   // t5: the kind picture (else nothing bound there)
              const D3D12_CPU_DESCRIPTOR_HANDLE *motion = nullptr); // t6: the motion picture (else nothing bound there)
    Renderer *r_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> window_pso_, depth_pso_, mask_pso_, interface_pso_;
};
}
