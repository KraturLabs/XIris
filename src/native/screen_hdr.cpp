// HDR output (screen_hdr.hpp): the window's screen, and the pass that turns a finished frame into HDR10.
#include "screen_hdr.hpp"
#include "native.hpp"
#include "pipeline.hpp"
#include "xi.hpp"
#include <d3dcompiler.h>
#include <string>
#include <vector>

namespace xi12::native {
namespace {
// Windows' SDR content brightness on the screen named `device` (\\.\DISPLAYn), in nits; 0 when not known.
float sdr_white(const wchar_t *device) {
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS) return 0;
    std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr) != ERROR_SUCCESS) return 0;
    for (UINT32 i = 0; i < paths; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof name, path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS || wcscmp(name.viewGdiDeviceName, device)) continue;
        DISPLAYCONFIG_SDR_WHITE_LEVEL white{};
        white.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof white, path[i].targetInfo.adapterId, path[i].targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&white.header) == ERROR_SUCCESS) return float(white.SDRWhiteLevel) / 1000.f * 80.f;   // (1000 is 80 nits)
    }
    return 0;
}

// One full-screen triangle. The picture as a gamma 2.2 screen shows it (BT.709 colours, 1 = paper white), into BT.2020
// and the PQ curve (SMPTE ST 2084, 1 = 10 000 nits). `white`: paper white / 10 000.
const char kShader[] = R"(
// The game's window copy clamps at white before applying tint (e.g. a fade).
// The interface is drawn in the game's display space, over that copy. Restore
// only the world light transmitted through it. Opaque text stays at paper white.
float3 through_interface(float3 picture, float4 world, float3 tint) {
    float3 h = max(world.rgb, 0);
    if (world.a < 0) return h;   // generated picture with its own interface and tint
    float3 copied = saturate(saturate(h) * tint);
    if (world.a < 1) return picture + world.a * (h * tint - copied);
    // Where no alpha blend was recorded, preserve changes from direct copies
    // and overlays. The original game copy rounds twice to eight bits.
    return all(abs(copied - picture) < 1.5 / 255) ? h * tint : picture;
}
cbuffer C : register(b0) { float3 tint; float white; float peak; float world_on; };   // (a float3 starts a 16-byte row)
Texture2D<float4> picture : register(t0);
Texture2D<float4> world : register(t1);
)" XI12_HLSL_WHOLE_PICTURE R"(float4 ps_main(float4 pos : SV_Position) : SV_Target {
    const int3 p = int3(pos.xy, 0);
    float3 v = saturate(picture.Load(p).rgb);
    const bool lit = world_on > 0;
    if (lit) v = through_interface(v, world.Load(p), tint);
    const float3x3 to2020 = {0.627404, 0.329283, 0.043313, 0.069097, 0.919540, 0.011362, 0.016391, 0.088013, 0.895595};
    float3 l = max(mul(to2020, pow(max(v, 0), 2.2)) * white, 0);
    if (lit) {   // the world's brightest channel rolled off from a knee toward the screen's peak (paper white never touched)
        const float m = max(l.r, max(l.g, l.b)), knee = min(max(0.6 * peak, white), peak), room = peak - knee;
        if (m > knee) l *= (room > 0 ? knee + room * (1 - exp(-(m - knee) / room)) : knee) / m;
    }
    const float3 y = pow(l, 0.1593017578125);
    return float4(pow((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y), 78.84375), 1);
}
)";
}

bool ScreenWatch::changed(HWND window) {
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    if (factory_ && factory_->IsCurrent() && monitor == monitor_) return false;
    monitor_ = monitor;
    factory_.Reset();
    CreateDXGIFactory1(IID_PPV_ARGS(&factory_));
    return true;
}

ScreenHdr ScreenWatch::now(HWND window) {
    ScreenHdr s;
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory_ && !s.found && factory_->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        Microsoft::WRL::ComPtr<IDXGIOutput> output;
        for (UINT j = 0; !s.found && adapter->EnumOutputs(j, &output) != DXGI_ERROR_NOT_FOUND; ++j) {
            Microsoft::WRL::ComPtr<IDXGIOutput6> output6;
            DXGI_OUTPUT_DESC1 d{};
            if (FAILED(output.As(&output6)) || FAILED(output6->GetDesc1(&d)) || d.Monitor != monitor) continue;
            s.found = true;
            s.on = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            s.peak = d.MaxLuminance;
            s.white = sdr_white(d.DeviceName);
        }
    }
    return s;
}

ID3D12PipelineState *Renderer::screen_pass() {
    const D3D12_DESCRIPTOR_RANGE range[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, 0, 0}};
    D3D12_ROOT_PARAMETER params[3]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants.Num32BitValues = 6;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    for (int i = 1; i < 3; ++i) {   // t0 the picture, t1 the HDR world
        params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[i].DescriptorTable = {1, &range[i - 1]};
        params[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    const D3D12_ROOT_SIGNATURE_DESC desc{3, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    Microsoft::WRL::ComPtr<ID3DBlob> blob, error;
    ID3DBlob *vs = shaders ? shaders->compile(kShader, "vs_main", "vs_5_0", "screen_hdr", nullptr, D3DCOMPILE_OPTIMIZATION_LEVEL3) : nullptr;
    ID3DBlob *ps = shaders ? shaders->compile(kShader, "ps_main", "ps_5_0", "screen_hdr", nullptr, D3DCOMPILE_OPTIMIZATION_LEVEL3) : nullptr;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    ID3D12PipelineState *made = nullptr;
    if (vs && ps && (screen_root_ || (SUCCEEDED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) &&
        SUCCEEDED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&screen_root_)))))) {
        p.pRootSignature = screen_root_;
        p.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        p.SampleMask = UINT_MAX;
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets = 1;
        p.RTVFormats[0] = DXGI_FORMAT_R10G10B10A2_UNORM;
        p.SampleDesc.Count = 1;
        dev->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&made));
    }
    return !made && shader_refused(*this, "screen_hdr") ? screen_pass() : made;
}

void Renderer::reload_screen_pass() {
#ifdef XI12_SHADER_RELOAD
    ID3D12PipelineState *made = screen_pso_ ? screen_pass() : nullptr;
    if (!made) return;
    shaders->keep(screen_pso_);   // (frame generation's thread may be drawing with it)
    screen_pso_ = made;
#endif
}

bool Renderer::set_hdr(bool on) {
    if (on == hdr) return true;
    if (!swap) return false;
    if (on && !screen_pso_) {   // the pass, once
        screen_pso_ = screen_pass();
        if (!screen_pso_) { log("native: HDR: its pass could not be made; the picture stays SDR"); return false; }
        screen_srv_ = srv_cpu.alloc();
        screen_rtv_ = rtv_cpu.alloc();
    }
    wait_idle();
    HRESULT hr = swap->ResizeBuffers(3, width, height, on ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM,
                                     tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
    if (FAILED(hr) && !on) {   // the buffers are still 10-bit: an 8-bit picture copied into them would lose the card
        static bool told = false;
        if (!told) { told = true; log("native: HDR: the swap chain could not go back to SDR (0x%08X): it stays HDR10, and is tried again", hr); }
        return false;
    }
    const bool ten_bit = on && SUCCEEDED(hr);   // (what the buffers are now)
    hdr = ten_bit;
    if (SUCCEEDED(hr)) hr = hdr_space();
    if (FAILED(hr) && on) {   // back to SDR as it was
        hdr = FAILED(swap->ResizeBuffers(3, width, height, DXGI_FORMAT_B8G8R8A8_UNORM, tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0)) && ten_bit;
        hdr_space();
    }
    log("native: swapchain %s -> 0x%08X", on ? "to HDR10 (10-bit, BT.2020, PQ)" : "to SDR (8-bit)", hr);
    return hdr == on;
}

HRESULT Renderer::hdr_space() {
    const DXGI_COLOR_SPACE_TYPE space = hdr ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    UINT support = 0;
    HRESULT hr = swap->CheckColorSpaceSupport(space, &support);
    if (SUCCEEDED(hr) && !(support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)) hr = DXGI_ERROR_UNSUPPORTED;
    return SUCCEEDED(hr) ? swap->SetColorSpace1(space) : hr;
}

void Renderer::to_screen(ID3D12GraphicsCommandList *l, ID3D12Resource *target, D3D12_CPU_DESCRIPTOR_HANDLE rtv,
                         D3D12_GPU_DESCRIPTOR_HANDLE picture, D3D12_GPU_DESCRIPTOR_HANDLE world, const float *tint, float white,
                         float peak) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {target, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET};
    l->ResourceBarrier(1, &b);
    dev->CreateRenderTargetView(target, nullptr, rtv);
    l->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    l->SetGraphicsRootSignature(screen_root_);
    l->SetPipelineState(screen_pso_);
    const float c[6]{tint[0], tint[1], tint[2], white / 10000.f, peak / 10000.f, world.ptr ? 1.f : 0.f};
    l->SetGraphicsRoot32BitConstants(0, 6, c, 0);
    l->SetGraphicsRootDescriptorTable(1, picture);
    l->SetGraphicsRootDescriptorTable(2, world.ptr ? world : picture);   // (unread without a world)
    const D3D12_RESOURCE_DESC d = target->GetDesc();
    const D3D12_VIEWPORT viewport{0, 0, float(d.Width), float(d.Height), 0, 1};
    const D3D12_RECT scissor{0, 0, LONG(d.Width), LONG(d.Height)};
    l->RSSetViewports(1, &viewport);
    l->RSSetScissorRects(1, &scissor);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    l->DrawInstanced(3, 1, 0, 0);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    l->ResourceBarrier(1, &b);
}
}
