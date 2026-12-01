#pragma once
// Whether the screen showing a window refreshes when a frame arrives (G-Sync, or a G-Sync Compatible screen with it on),
// from NVIDIA's driver: NVAPI through the driver's own 32-bit nvapi.dll (nvapi_QueryInterface and the published function
// ids; no NVIDIA library linked). Frame generation paces its frames by time on such a screen and on vblanks elsewhere.
#include <windows.h>

namespace xi12::native {
struct ScreenVrr {
    int follows = -1;   // 1 it does, 0 it does not, -1 unknown (not NVIDIA, an older driver, or a call failed)
    unsigned bits = 0;  // NV_GET_VRR_INFO's flags as the driver gave them (enabled, possible, requested, indicator, in VRR mode)
};
ScreenVrr screen_vrr(HWND window);

// NVIDIA's frame pacing aids as a 32-bit process reaches them (for the log, at frame generation's start; nothing is
// changed): flip metering on the swap chain's queue (NvAPI_D3D12_SetFlipConfig with metering off: the driver's status and
// its feedback, bit 0 no independent flip, bit 1 mirroring) and Reflex on the device (NvAPI_D3D_GetSleepStatus). Status
// 0 is NVIDIA's OK; -1000: not reached (no driver entry, or no display).
struct NvidiaPacing { int flip = -1000; unsigned flip_feedback = 0; int reflex = -1000; bool low_latency = false, iflip = false; };
NvidiaPacing nvidia_pacing(IUnknown *queue, IUnknown *device, HWND window);

// NVIDIA Reflex's low latency mode on the device (NvAPI_D3D_SetSleepMode), on while frame generation runs, as NVIDIA asks:
// the status (0 NVIDIA's OK, -1000 not reached). While it is on, nvidia_frame_start (NvAPI_D3D_Sleep) once at the start of
// every frame lets the driver wait where it lowers the delay most.
int nvidia_low_latency(IUnknown *device, bool on);
int nvidia_low_latency_status(IUnknown *device);   // 1 on, 0 off, -1 not known
void nvidia_frame_start(IUnknown *device);
}
