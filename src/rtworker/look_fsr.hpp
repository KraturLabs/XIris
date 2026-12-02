#pragma once
// AMD's FSR upscaler in the look helper: its native anti-aliasing at full size (in DLAA's place), Quality, Balanced and
// Performance smaller. Our own calls through AMD's FidelityFX API (its headers, outside the repository); AMD's signed
// amd_fidelityfx_loader_dx12.dll beside the helper, which finds amd_fidelityfx_upscaler_dx12.dll there.
#include "look_upscale.hpp"
#include <cstdio>
#include <windows.h>

namespace xi12::look {
class Fsr final : public Upscaler {
  public:
    // AMD's loader from `folder` (the helper's own), its functions found. False: why().
    bool start(ID3D12Device *dev, const wchar_t *folder, FILE *log);
    bool create(ID3D12GraphicsCommandList *list, unsigned render_w, unsigned render_h, unsigned output_w, unsigned output_h,
                unsigned mode) override;   // (needs no list: nothing is recorded)
    bool evaluate(ID3D12GraphicsCommandList *list, const Inputs &in) override;
    void release() override;
    void shutdown();                 // the feature and the loader; start may follow
    bool started() const { return module_ != nullptr; }
    bool ready() const override { return context_ != nullptr; }
    unsigned long long memory() override;
    const char *name() const override { return "FSR"; }
    uint32_t kind() const override { return UpscalerFsr; }
    const char *version() const { return version_; }   // the provider AMD's loader chose ("" before one is made)

  private:
    bool fail(const char *what, unsigned result);
    HMODULE module_ = nullptr;
    ID3D12Device *dev_ = nullptr;
    FILE *log_ = nullptr;
    void *functions_ = nullptr;   // ffxFunctions
    void *context_ = nullptr;     // ffxContext
    const char *version_ = "";
    LARGE_INTEGER last_{};        // the last evaluate's time (FSR takes the time between frames)
    char why_text_[200]{};
};
}
