#pragma once

// Windows, fixed-width ABI shared by the 32-bit renderer and 64-bit VR presenter.
// The presenter owns HostState; the renderer owns ProducerState. Slot ownership:
// Free -> Writing (renderer) -> Ready -> Reading (presenter) -> Free.
// Ready is published only AFTER the producer's ready-fence signal has been queued.
// Reading remains held until the presenter's GPU copy has completed.
#include <windows.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cwchar>

namespace xi12::vr {
constexpr wchar_t mapping_name[] = L"Local\\XIris-VR";
constexpr uint32_t magic = 0x56524958, version = 5, slot_count = 4;
enum SlotState : LONG { Free, Writing, Ready, Reading };
enum Request : LONG { Enable = 1, Disable = 2, Recenter = 4, Quit = 8, Restart = 16 };

struct Pose { float x, y, z, w; float px, py, pz, pad; };
struct Fov { float left, right, up, down; };
struct Eye { Pose pose; Fov fov; };

// The VR controllers as a gamepad, in XInput's own terms (buttons, triggers 0 to 255, sticks -32767 to 32767).
struct Pad { uint16_t active, buttons; uint8_t trigger[2]; int16_t left[2], right[2]; uint16_t pad; };
struct alignas(8) HostState {
    uint32_t pid, generation, space_generation, enabled;
    uint32_t width, height, format, fake;
    float near_z, units_per_metre;
    int64_t display_time, qpc;
    uint64_t adapter_luid;
    Eye eyes[2];
    Pad pad;
    // Version 5: the refreshes the headset got a game picture at, and of them those spacewarp moved (counts since start;
    // the frame rate box's SW line).
    uint32_t presented, warped;
};
struct PanelSettings {
    float distance,angle,down,scale;
    uint32_t revision,reserved;
};
struct alignas(8) ProducerState {
    uint32_t pid, generation, host_generation, width;
    uint32_t height, format, ui_width, ui_height;
    PanelSettings panel;
    // Spacewarp (version 4): each slot's "depth" (R32_FLOAT) and "motion" (R16G16_FLOAT) arrays, an eye a slice, at this
    // size (0: none), and whether the headset program is to warp the eyes to the time and head pose each is shown at.
    uint32_t motion_width, motion_height, warp, reserved;
};
// NamesApart: the slot's "names" array (the eyes' size and format, premultiplied) holds the eyes' names, left out of the
// eyes: the headset program lays it over each eye after warping it (names have no depth or motion of their own there).
enum WarpBits : uint32_t { LeftMotion = 1, RightMotion = 2, WarpPictures = 4, NamesApart = 8 };
struct alignas(8) FrameSlot {
    volatile LONG state;
    uint32_t frame_id;
    uint64_t ready_value;
    int64_t render_qpc;
    uint32_t space_generation, has_ui;
    Eye eyes[2];
    float world_up[4];   // the game's up in the recentred room, as this frame's camera has it
    // Spacewarp (version 4). The depth is the eye's projection's (near 0, far 1); the motion is, per pixel, where the point
    // was the frame before less where it is now, in pixels of the motion size, unjittered. `previous`: the eyes' poses that
    // frame (the motion's other end), `previous_qpc` its start; `projection`: each eye's _11, _22, _31, _32, _33, _34, _43
    // (view space in game units: the eye's pose space times units_per_metre). `warp`: WarpBits (a motion bit is clear after
    // a jump or a fresh start: the motion is then not the frame's).
    Pose previous[2];
    int64_t previous_qpc;
    float projection[2][8];
    uint32_t warp, reserved;
};
struct alignas(8) Header {
    uint32_t magic_value, version_value;
    volatile LONG host_sequence, producer_sequence, requests;
    // Presenter resets slots and acknowledges only after opening this generation.
    // Producer waits for this ACK before writing any slots; it never resets them.
    volatile LONG consumer_generation;
    HostState host;
    ProducerState producer;
    FrameSlot slots[slot_count];
};
static_assert(sizeof(Pose) == 32 && sizeof(Eye) == 48);
static_assert(sizeof(Pad) == 16 && sizeof(HostState) == 184 && sizeof(ProducerState) == 72 && sizeof(FrameSlot) == 288);
static_assert(offsetof(Header, host) == 24 && offsetof(Header, slots) == 280 && sizeof(Header) == 1432);

template<class T> inline bool snapshot(volatile LONG &sequence, const T &source, T &dest) {
    const LONG before = InterlockedCompareExchange(&sequence, 0, 0);
    if (before & 1) return false;
    std::memcpy(&dest, &source, sizeof dest);
    MemoryBarrier();
    return InterlockedCompareExchange(&sequence, 0, 0) == before;
}
template<class T> inline void publish(volatile LONG &sequence, T &dest, const T &source) {
    InterlockedIncrement(&sequence);
    std::memcpy(&dest, &source, sizeof dest);
    InterlockedIncrement(&sequence);
}
inline void resource_name(wchar_t (&name)[128], uint32_t pid, uint32_t generation, const wchar_t *kind, uint32_t slot = 0) {
    swprintf_s(name, L"Local\\XI12-VR-%u-%u-%ls-%u", pid, generation, kind, slot);
}
inline uint64_t luid_bits(LUID luid) { uint64_t result; std::memcpy(&result, &luid, sizeof result); return result; }
inline int64_t qpc_now() { LARGE_INTEGER value; QueryPerformanceCounter(&value); return value.QuadPart; }
} // namespace xi12::vr
