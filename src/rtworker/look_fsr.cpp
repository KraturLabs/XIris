// AMD's FSR upscaler in the look helper (look_fsr.hpp).
#include "look_fsr.hpp"
#include <cmath>
#include <string>
#include <ffx_api.h>
#include <ffx_api_loader.h>
#include <dx12/ffx_api_dx12.h>
#include <ffx_upscale.h>

namespace xi12::look {
namespace {
FILE *g_log = nullptr;   // AMD's own messages go to the helper's log (its callback carries no context of ours)
void message(uint32_t type, const wchar_t *text) {
    if (g_log) {
        fprintf(g_log, "fsr: AMD %s: %ls\n", type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", text);
        fflush(g_log);
    }
}
ffxFunctions &F(void *p) { return *static_cast<ffxFunctions *>(p); }
}

bool Fsr::fail(const char *what, unsigned result) {
    result_ = result;
    snprintf(why_text_, sizeof why_text_, "%s (%u)", what, result);
    why_ = why_text_;
    if (log_) {
        fprintf(log_, "fsr: %s\n", why_text_);
        fflush(log_);
    }
    return false;
}

bool Fsr::start(ID3D12Device *dev, const wchar_t *folder, FILE *log) {
    log_ = g_log = log;
    dev_ = dev;
    // By its full path, so no other folder's copy is taken; it loads the upscaler from its own folder.
    const std::wstring path = std::wstring(folder) + L"\\amd_fidelityfx_loader_dx12.dll";
    module_ = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module_)
        return fail("AMD's amd_fidelityfx_loader_dx12.dll is not beside the helper", unsigned(GetLastError()));
    auto *f = new ffxFunctions{};
    ffxLoadFunctions(f, module_);
    functions_ = f;
    if (!f->CreateContext || !f->DestroyContext || !f->Configure || !f->Query || !f->Dispatch) {
        shutdown();
        return fail("AMD's loader lacks the FidelityFX API", 0);
    }
    why_ = "started";
    return true;
}

bool Fsr::create(ID3D12GraphicsCommandList *, unsigned render_w, unsigned render_h, unsigned output_w, unsigned output_h,
                 unsigned mode) {
    if (!functions_)
        return fail("not started", result_);
    ffxCreateContextDescUpscaleVersion version{};
    version.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
    version.version = FFX_UPSCALER_VERSION;
    ffxCreateBackendDX12Desc backend{};
    backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    backend.header.pNext = &version.header;
    backend.device = dev_;
    ffxCreateContextDescUpscale c{};
    c.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    c.header.pNext = &backend.header;
    // The picture is 8-bit and gamma encoded (no HDR, non-linear), with no exposure of its own; depth near 0, far 1.
    c.flags = FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE;
    c.maxRenderSize = {render_w, render_h};
    c.maxUpscaleSize = {output_w, output_h};
    c.fpMessage = message;
    ffxContext context = nullptr;
    const ffxReturnCode_t r = F(functions_).CreateContext(&context, &c.header, nullptr);
    if (r != FFX_API_RETURN_OK || !context)
        return fail("AMD's loader could not make FSR", r);
    context_ = context;
    // AMD's advice: effects at most 0.9 reactive (the mask goes to 1 where an effect changed the picture fully).
    float reactive = 0.9f;
    ffxConfigureDescUpscaleKeyValue key{};
    key.header.type = FFX_API_CONFIGURE_DESC_TYPE_UPSCALE_KEYVALUE;
    key.key = FFX_API_CONFIGURE_UPSCALE_KEY_FREACTIVENESSSCALE;
    key.ptr = &reactive;
    F(functions_).Configure(&context_, &key.header);
    ffxQueryGetProviderVersion provider{};
    provider.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
    version_ = F(functions_).Query(&context_, &provider.header) == FFX_API_RETURN_OK && provider.versionName ? provider.versionName : "?";
    mode_ = mode;
    render_w_ = render_w, render_h_ = render_h, output_w_ = output_w, output_h_ = output_h;
    result_ = r;
    why_ = "in use";
    last_.QuadPart = 0;
    return true;
}

bool Fsr::evaluate(ID3D12GraphicsCommandList *list, const Inputs &in) {
    if (!context_)
        return false;
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const float ms = last_.QuadPart ? float(double(now.QuadPart - last_.QuadPart) * 1000.0 / double(frequency.QuadPart)) : 16.7f;
    last_ = now;
    ffxDispatchDescUpscale d{};
    d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList = list;
    d.color = ffxApiGetResourceDX12(in.colour, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.depth = ffxApiGetResourceDX12(in.depth, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.motionVectors = ffxApiGetResourceDX12(in.motion, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.reactive = ffxApiGetResourceDX12(in.bias, FFX_API_RESOURCE_STATE_COMPUTE_READ);   // (null: none)
    d.output = ffxApiGetResourceDX12(in.output, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    d.jitterOffset = {in.jitter_x, in.jitter_y};
    d.motionVectorScale = {1.f, 1.f};   // our vectors are already in render pixels
    d.renderSize = {in.render_w, in.render_h};
    d.upscaleSize = {output_w_, output_h_};
    d.enableSharpening = false;   // (the renderer sharpens after, native.sharpen)
    d.frameTimeDelta = ms > 0.f && ms < 1000.f ? ms : 16.7f;
    d.preExposure = 1.f;
    d.reset = in.reset;
    // The camera from the slot's projection (row vectors: _22 the height of view's cotangent, _33 and _43 the depth
    // range's), or plain values where it is not a perspective one.
    d.cameraNear = 0.1f, d.cameraFar = 1000.f, d.cameraFovAngleVertical = 1.f;
    if (const float *p = in.projection; p && p[5] > 0.f && p[10] > 0.f && p[10] < 1.f && p[14] < 0.f) {
        d.cameraFovAngleVertical = 2.f * std::atan(1.f / p[5]);
        d.cameraNear = -p[14] / p[10];
        d.cameraFar = p[14] / (1.f - p[10]);
    }
    d.viewSpaceToMetersFactor = 1.f;
    d.flags = FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
    const ffxReturnCode_t r = F(functions_).Dispatch(&context_, &d.header);
    result_ = r;   // the caller logs a change (an evaluate runs every frame)
    return r == FFX_API_RETURN_OK;
}

unsigned long long Fsr::memory() {
    if (!context_)
        return 0;
    FfxApiEffectMemoryUsage usage{};
    ffxQueryDescUpscaleGetGPUMemoryUsage q{};
    q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE;
    q.gpuMemoryUsageUpscaler = &usage;
    return F(functions_).Query(&context_, &q.header) == FFX_API_RETURN_OK ? usage.totalUsageInBytes : 0;
}

void Fsr::release() {
    if (context_)
        F(functions_).DestroyContext(&context_, nullptr);
    context_ = nullptr;
    version_ = "";
    mode_ = render_w_ = render_h_ = output_w_ = output_h_ = 0;
}

void Fsr::shutdown() {
    release();
    delete static_cast<ffxFunctions *>(functions_);
    functions_ = nullptr;
    if (module_)
        FreeLibrary(module_);
    module_ = nullptr;
    why_ = "not started";
}
}
