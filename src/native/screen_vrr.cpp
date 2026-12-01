// The screen's variable refresh (screen_vrr.hpp).
#include "screen_vrr.hpp"

namespace xi12::native {
namespace {
// NVAPI's interface (nvapi.h, nvapi_interface.h; MIT): calls are __cdecl and return 0 on success.
using Query = void *(__cdecl *)(unsigned id);
using Initialize = int(__cdecl *)();
using DisplayIdByName = int(__cdecl *)(const char *name, unsigned *id);
struct VrrInfo {   // NV_GET_VRR_INFO_V1
    unsigned version;
    unsigned bits;   // bit 0 bIsVRREnabled, 1 bIsVRRPossible, 2 bIsVRRRequested, 3 bIsVRRIndicatorEnabled, 4 bIsDisplayInVRRMode
    unsigned reserved[4];
};
using GetVrrInfo = int(__cdecl *)(unsigned display, VrrInfo *info);
struct FlipConfig {   // NV_FLIP_CONFIG_V2
    unsigned version, frames_per_batch, feedback, presented_per_batch;
    float time_per_batch_ms, min_control_frame_ms;
};
using SetFlipConfig = int(__cdecl *)(IUnknown *queue, UINT vidpn_source, FlipConfig *config);
using NvBool = unsigned char;
struct SleepStatus {   // NV_GET_SLEEP_STATUS_PARAMS_V1
    unsigned version;
    NvBool low_latency, fullscreen_vrr, control_panel_vsync;
    unsigned sleep_interval_us;
    NvBool game_sleep, fullscreen_iflip;
    unsigned char fg_multiplier;
    NvBool dfg_control;
    unsigned dfg_target_us;
    unsigned char reserved[114];
};
using GetSleepStatus = int(__cdecl *)(IUnknown *device, SleepStatus *status);
struct SleepMode {   // NV_SET_SLEEP_MODE_PARAMS_V1
    unsigned version;
    NvBool low_latency, boost;
    unsigned minimum_interval_us;
    NvBool use_markers, min_queue_time;
    unsigned char reserved[30];
};
static_assert(sizeof(SleepMode) == 44, "NV_SET_SLEEP_MODE_PARAMS_V1");
using SetSleepMode = int(__cdecl *)(IUnknown *device, SleepMode *params);
using Sleep = int(__cdecl *)(IUnknown *device);
constexpr unsigned kInitialize = 0x0150E828, kDisplayIdByName = 0xAE457190, kGetVrrInfo = 0xDF8FDA57,
                   kSetFlipConfig = 0xF3148C42, kGetSleepStatus = 0xAEF96CA1, kSetSleepMode = 0xAC1CA9E0, kSleep = 0x852CD1D2;

struct Api {
    DisplayIdByName by_name = nullptr;
    GetVrrInfo vrr = nullptr;
    SetFlipConfig flip = nullptr;
    GetSleepStatus sleep = nullptr;
    SetSleepMode sleep_mode = nullptr;
    Sleep frame_sleep = nullptr;
};
const Api &api() {
    static const Api a = [] {
        Api out;
        HMODULE m = LoadLibraryW(L"nvapi.dll");   // (the driver's; a 32-bit process gets the 32-bit one)
        const auto query = m ? reinterpret_cast<Query>(GetProcAddress(m, "nvapi_QueryInterface")) : nullptr;
        const auto init = query ? reinterpret_cast<Initialize>(query(kInitialize)) : nullptr;
        if (!init || init() != 0) return out;
        out.by_name = reinterpret_cast<DisplayIdByName>(query(kDisplayIdByName));
        out.vrr = reinterpret_cast<GetVrrInfo>(query(kGetVrrInfo));
        out.flip = reinterpret_cast<SetFlipConfig>(query(kSetFlipConfig));
        out.sleep = reinterpret_cast<GetSleepStatus>(query(kGetSleepStatus));
        out.sleep_mode = reinterpret_cast<SetSleepMode>(query(kSetSleepMode));
        out.frame_sleep = reinterpret_cast<Sleep>(query(kSleep));
        return out;
    }();
    return a;
}
// The window's display as the driver numbers its video present sources (gdi32's thunk; false: not found).
bool vidpn_source(HWND window, UINT &source) {
    struct OpenFromName { WCHAR device[32]; UINT adapter; LUID luid; UINT vidpn_source; };   // D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME
    struct Close { UINT adapter; };
    using Open = LONG(APIENTRY *)(OpenFromName *);
    using CloseAdapter = LONG(APIENTRY *)(const Close *);
    HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
    const auto open = gdi ? reinterpret_cast<Open>(GetProcAddress(gdi, "D3DKMTOpenAdapterFromGdiDisplayName")) : nullptr;
    const auto close = gdi ? reinterpret_cast<CloseAdapter>(GetProcAddress(gdi, "D3DKMTCloseAdapter")) : nullptr;
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof monitor;
    if (!open || !close || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;
    OpenFromName o{};
    lstrcpynW(o.device, monitor.szDevice, 32);
    if (open(&o) < 0)
        return false;
    const Close c{o.adapter};
    close(&c);
    source = o.vidpn_source;
    return true;
}
}

NvidiaPacing nvidia_pacing(IUnknown *queue, IUnknown *device, HWND window) {
    NvidiaPacing out;
    const Api &a = api();
    UINT source = 0;
    if (a.flip && queue && vidpn_source(window, source)) {
        FlipConfig config{};
        config.version = sizeof config | (2u << 16);   // MAKE_NVAPI_VERSION(NV_FLIP_CONFIG_V2, 2)
        config.presented_per_batch = 1;                // (metering off: a frame a batch, as presented)
        out.flip = a.flip(queue, source, &config);
        out.flip_feedback = config.feedback;
    }
    if (a.sleep && device) {
        SleepStatus status{};
        status.version = sizeof status | (1u << 16);   // MAKE_NVAPI_VERSION(NV_GET_SLEEP_STATUS_PARAMS_V1, 1)
        out.reflex = a.sleep(device, &status);
        out.low_latency = status.low_latency != 0;
        out.iflip = status.fullscreen_iflip != 0;
    }
    return out;
}

int nvidia_low_latency(IUnknown *device, bool on) {
    const Api &a = api();
    if (!a.sleep_mode || !device) return -1000;
    SleepMode mode{};
    mode.version = sizeof mode | (1u << 16);   // MAKE_NVAPI_VERSION(NV_SET_SLEEP_MODE_PARAMS_V1, 1)
    mode.low_latency = on;                     // (no boost, no frame cap of NVIDIA's: XIris holds the rate)
    return a.sleep_mode(device, &mode);
}

int nvidia_low_latency_status(IUnknown *device) {
    const Api &a = api();
    SleepStatus status{};
    status.version = sizeof status | (1u << 16);
    if (!a.sleep || !device || a.sleep(device, &status) != 0) return -1;
    return status.low_latency ? 1 : 0;
}

void nvidia_frame_start(IUnknown *device) {
    const Api &a = api();
    if (a.frame_sleep && device) a.frame_sleep(device);
}

ScreenVrr screen_vrr(HWND window) {
    ScreenVrr out;
    const Api &a = api();
    MONITORINFOEXA monitor{};
    monitor.cbSize = sizeof monitor;
    unsigned display = 0;
    if (!a.by_name || !a.vrr || !GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor) ||
        a.by_name(monitor.szDevice, &display) != 0)
        return out;
    VrrInfo info{};
    info.version = sizeof info | (1u << 16);   // MAKE_NVAPI_VERSION(NV_GET_VRR_INFO_V1, 1)
    if (a.vrr(display, &info) != 0)
        return out;
    out.bits = info.bits & 31;
    // Active now, or on for this screen and asked for (a window gets it once it is in front).
    out.follows = (info.bits & 1) || (info.bits & 16) || ((info.bits & 2) && (info.bits & 4)) ? 1 : 0;
    return out;
}
}
