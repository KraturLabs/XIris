#pragma once
// DLSS Ray Reconstruction in the look helper, for path tracing: it removes the grain of the traced picture and brings it to
// the result's size, in DLSS's place (look_sr.hpp). Our own D3D12 calls through NVIDIA's public SDK helpers
// (nvsdk_ngx_helpers_dlssd_d3d.h, outside the repository); NVIDIA's nvngx_dlssd.dll where its nvngx_dlss.dll is.
#include "look_ngx.hpp"
#include "look_protocol.hpp"

namespace xi12::look {
class Rr {
  public:
    // On a started NGX: Ray Reconstruction available, and its own parameter map. False: why().
    bool start(Ngx &ngx);
    // The feature for `mode` (DLSS's modes; render size to output size), recorded on `list` (an open direct list; execute
    // and finish it before the first evaluate; on a failure, release() without executing it).
    // `preset`: its model, 0 NVIDIA's default (what its guide recommends), 1 D, 2 E, 3 F.
    bool create(ID3D12GraphicsCommandList *list, unsigned render_w, unsigned render_h, unsigned output_w, unsigned output_h,
                unsigned mode, unsigned preset = 0);
    unsigned preset() const { return preset_; }
    // One evaluate. Inputs in NON_PIXEL_SHADER_RESOURCE, `output` in UNORDERED_ACCESS.
    //   colour: the grainy traced picture, float, in the game's own colour units (they are averaged as they are);
    //   albedo, specular: each pixel's diffuse and specular colour (the sky: 0.5 and 0);
    //   normals: world space, unit (the sky: 0), with the roughness in alpha;
    //   motion, depth, the shift, reset: as DLSS takes them (look_sr.hpp);
    //   view, projection: world to view and view to clip, row vectors.
    struct Inputs {
        ID3D12Resource *colour, *albedo, *specular, *normals, *motion, *depth, *output;
        ID3D12Resource *reach;   // how far each pixel's mirror ray went, world units (the sky and matte surfaces: 65504)
        // The same picture before what was laid over its light (the game's effects), in the same format: where the two
        // differ it takes the colour for something see-through over the surface, not for grain or a moved surface.
        ID3D12Resource *under;
        unsigned render_w, render_h;
        float jitter_x, jitter_y;
        bool reset;
        const float *view, *projection;
    };
    bool evaluate(ID3D12GraphicsCommandList *list, const Inputs &in);
    void release();                  // the feature, once the GPU is done with it
    void shutdown();                 // the feature and the parameter map (before NGX's own shutdown); start may follow
    bool started() const { return params_ != nullptr; }
    bool ready() const { return handle_ != nullptr; }
    unsigned mode() const { return mode_; }
    unsigned render_width() const { return render_w_; }
    unsigned render_height() const { return render_h_; }
    unsigned output_width() const { return output_w_; }
    unsigned output_height() const { return output_h_; }
    const char *why() const { return why_; }
    unsigned result() const { return result_; }
    unsigned long long memory();     // its video memory, from NVIDIA's stats (0 if unknown)

  private:
    bool fail(const char *what, unsigned result);
    Ngx *ngx_ = nullptr;
    void *params_ = nullptr, *handle_ = nullptr;
    unsigned mode_ = 0, render_w_ = 0, render_h_ = 0, output_w_ = 0, output_h_ = 0, result_ = 0, preset_ = 0;
    const char *why_ = "not started";
    char why_text_[200]{};
    float view_[16]{}, projection_[16]{};   // (NVIDIA's call takes them by pointer)
};
}
