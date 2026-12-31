// The material inspector, a developer's tool: what it says and how to use it is at the top of material_inspect.cpp. Compiled
// in only with the CMake option XI12_SHADER_RELOAD (nothing here exists without it).
#pragma once
#ifdef XI12_SHADER_RELOAD
#include "native.hpp"
#include "material_maps.hpp"
#include <DirectXMath.h>
#include <DirectXPackedVector.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace xi12::native {
// What our scenery decided for one draw, written down as it was drawn (scenery_renderer.cpp's render).
struct InspectDraw {
    char model[17]{};
    unsigned surface = 0, lod = 0, alpha_mode = 0;   // lod: 0 the far model, 1 the middle, 2 the near one
    float origin[3]{};
    bool textured = false, bump = false, blend = false, transport = false, water = false, sea = false, water_sheet = false, water_picture = false;
    bool layer = false;   // a ground layer whose material was drawn over the solid piece's
    uint64_t identity = 0;
    unsigned width = 0, height = 0, format = 0, bump_width = 0, bump_height = 0;
    MaterialLabel label;
    unsigned label_from = 0;        // material_label_from
    bool labels = false;            // the label and the grid were taken for this draw
    bool reflections = false;       // Surface Reflections: without it no draw takes any
    int grid = 0, grid_known = 0;   // the finish grid's one-based tile as used, and as the tables have it (0: none)
    MaterialMaps::Facts pack;
    bool mapped = false;            // the pack's maps were bound
    unsigned finish = 0;            // the channels taken from them (MaterialMaps::Channels)
    float strength = 0;             // Material Maps, 1 for 100 %
    bool check = false;             // Material Map Coverage is on
};

class MaterialInspect {
public:
    enum View : unsigned { Off, Normals, Roughness, Metal, Class, Relief, Source, Views };
    int command(const char *line);                                  // "inspect" and what follows it: 1 when understood
    unsigned answer(const char *what, char *out, unsigned size);   // the export's (xi12_inspect)

    // The scenery pass, `width` x `height`, with our own light: true when this frame is to be written down. Then `add` for
    // each draw (its number, from 1), and the draws once more into `targets`.
    bool begin(Renderer &r, unsigned width, unsigned height, const DirectX::XMFLOAT4X4 &view);
    unsigned add(const InspectDraw &draw) { draws_.push_back(draw); return unsigned(draws_.size()); }
    void layer() { if (!draws_.empty()) draws_.back().layer = true; }   // the last one's material was drawn over the solid piece's
    static constexpr unsigned kTargets = 3;
    static constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R32G32B32A32_UINT;
    void targets(Renderer &r, D3D12_CPU_DESCRIPTOR_HANDLE (&out)[kTargets]);
    bool begun() const { return begun_; }

    // The world picture complete: what the frame's own pictures hold is read beside it, the view is made.
    struct Frame {
        ID3D12Resource *surface = nullptr, *lamps = nullptr, *sun_depth = nullptr;   // (LookSunTargets'), readable
        D3D12_CPU_DESCRIPTOR_HANDLE depth{};   // the world's depth, readable
        float depth_step = 0;                  // one step of it
        float projection[16]{}, jitter[2]{};
        unsigned window_width = 0, window_height = 0;
        DXGI_FORMAT window_format = DXGI_FORMAT_UNKNOWN;
    };
    void cut(Renderer &r, const Frame &f);
    bool show(Renderer &r, Image &window);   // the view, if one is on, over the finished picture
    void finish(Renderer &r);                // after Present: the answers read and written
    void release(Renderer &r);

private:
    struct Picture {
        ID3D12Resource *res = nullptr;
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
        unsigned rtv = ~0u, srv = ~0u;
    };
    bool make(Renderer &r, Picture &p, unsigned width, unsigned height, DXGI_FORMAT format, bool readable);
    void drop(Renderer &r, Picture &p);
    bool pipelines(Renderer &r, DXGI_FORMAT window);
    bool buffers(Renderer &r, uint64_t bytes);
    std::string pixel_line(const uint32_t *p, unsigned x, unsigned y) const;
    std::string list_lines(const uint32_t *counts) const;

    Picture told_[kTargets], view_;
    unsigned width_ = 0, height_ = 0, view_width_ = 0, view_height_ = 0;
    DXGI_FORMAT view_format_ = DXGI_FORMAT_UNKNOWN;
    unsigned frame_srv_[3]{~0u, ~0u, ~0u};
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> view_pso_, pixels_pso_, count_pso_;
    DXGI_FORMAT pso_format_ = DXGI_FORMAT_UNKNOWN;
    bool failed_ = false;
    ID3D12Resource *out_ = nullptr, *read_ = nullptr;
    D3D12_RESOURCE_STATES out_state_ = D3D12_RESOURCE_STATE_COMMON;
    uint64_t bytes_ = 0;

    std::vector<InspectDraw> draws_;
    DirectX::XMFLOAT4X4 view_to_world_{};
    Frame frame_;
    bool begun_ = false, reading_ = false, due_ = false, listing_ = false;
    std::vector<std::pair<unsigned, unsigned>> asked_;   // the pixels this reading is of
    uint64_t serial_done_ = 0, read_ms_ = 0, view_frame_ = ~0ull, number_ = 0, seen_ms_ = 0;
};
MaterialInspect &material_inspect();   // the process' one
int material_inspect_command(const char *line);
// The colours of the class view: kinds 0 to 12 as in material_grids.inc, 13 to 15 a character's polished metal, leather, face.
extern const uint8_t kInspectColours[16][3];
extern const char *const kInspectKinds[16];
}
#endif
