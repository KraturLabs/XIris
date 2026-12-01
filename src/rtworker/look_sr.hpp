#pragma once
// DLSS Super Resolution in the look helper: DLAA at full
// size; Stage 6 adds Quality, Balanced and Performance. Our own D3D12 calls through NVIDIA's public SDK helpers
// (nvsdk_ngx_helpers_d3d.h, outside the repository); NVIDIA's nvngx_dlss.dll in native.nvidia_dir or beside the helper.
#include "look_ngx.hpp"
#include "look_protocol.hpp"

namespace xi12::look {
class Sr {
  public:
    // On a started NGX: DLSS available, and its own parameter map. False: why().
    bool start(Ngx &ngx);
    // The feature for `mode` (render size to output size), recorded on `list` (an open direct list; execute and finish it
    // before the first evaluate; on a failure, release() without executing it). The preset is set explicitly: K for DLAA,
    // Quality and Balanced, M for Performance.
    bool create(ID3D12GraphicsCommandList *list, unsigned render_w, unsigned render_h, unsigned output_w, unsigned output_h,
                unsigned mode);
    // One evaluate: inputs in NON_PIXEL_SHADER_RESOURCE, `output` (unordered access) in UNORDERED_ACCESS. Colour: our 8-bit
    // UNORM world picture (gamma encoded, LDR); motion: previous minus current, render pixels, unshifted; depth near 0,
    // far 1; the shift: render pixels, x right, y down, as applied to the picture.
    bool evaluate(ID3D12GraphicsCommandList *list, ID3D12Resource *colour, ID3D12Resource *motion, ID3D12Resource *depth,
                  ID3D12Resource *output, unsigned render_w, unsigned render_h, float jitter_x, float jitter_y, bool reset,
                  ID3D12Resource *bias = nullptr);   // bias: R8, where this frame's colour is to be trusted over the history
    void release();                  // the feature, once the GPU is done with it
    void shutdown();                 // the feature and the parameter map (before NGX's own shutdown); start may follow
    bool started() const { return params_ != nullptr; }
    bool ready() const { return handle_ != nullptr; }
    unsigned mode() const { return mode_; }
    unsigned render_width() const { return render_w_; }
    unsigned render_height() const { return render_h_; }
    unsigned output_width() const { return output_w_; }
    unsigned output_height() const { return output_h_; }
    unsigned preset() const { return preset_; }
    const char *why() const { return why_; }
    unsigned result() const { return result_; }
    unsigned long long memory();     // DLSS's video memory, from NVIDIA's stats (0 if unknown)

  private:
    bool fail(const char *what, unsigned result);
    Ngx *ngx_ = nullptr;
    void *params_ = nullptr, *handle_ = nullptr;
    unsigned mode_ = 0, render_w_ = 0, render_h_ = 0, output_w_ = 0, output_h_ = 0, preset_ = 0, result_ = 0;
    const char *why_ = "not started";
    char why_text_[200]{};
};
}
