#include "vr_pad.hpp"
#include "client_discovery.hpp"
#include "xi.hpp"
#include <cstdlib>
#include <cstring>

namespace xi12::native {
VrPad *VrPad::live_ = nullptr;
VrPad::Read VrPad::read_ = nullptr;
bool VrPad::init() {
    const auto code = ClientText::loaded(reinterpret_cast<uintptr_t>(GetModuleHandleW(L"FFXiMain.dll")));
    // The load of the game's XInput helper; the read that calls through the pointer stored there; the pad's device search,
    // which marks one as connected; the input update that asks for that mark before it reads, and without it asks whether
    // the gamepad is on (to search again).
    const auto load = code.find("A0 ?? ?? ?? ?? 84 C0 74 53 81 C1 ?? ?? 00 00 51 FF 15 ?? ?? ?? ?? 85 C0 A3 ?? ?? ?? ?? 74 3D 56 8B 35");
    const auto read = load ? load + 0x90 : 0;
    const auto search = code.find("8B 0D ?? ?? ?? ?? 89 81 ?? ?? 00 00 8B 0D ?? ?? ?? ?? 8A 81 ?? ?? 00 00 84 C0 74");
    const auto update = code.find("8A 83 ?? ?? 00 00 84 C0 0F 84 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 8A 41 1C 8A 0D");
    const auto none = update ? update + 14 + *reinterpret_cast<const int32_t *>(update + 10) : 0;
    if (!load || !search || !update ||
        !code.matches(read, "A1 ?? ?? ?? ?? 85 C0 74 1B A1 ?? ?? ?? ?? 85 C0 74 12 8B 4C 24 08 8B 54 24 04 51 52 FF D0 83 C4 08 C2 08 00 B8 01 00 00 00 C2 08 00") ||
        *reinterpret_cast<const uint32_t *>(read + 10) != *reinterpret_cast<const uint32_t *>(load + 0x2f) ||
        !(input_ = code.data_operand(search + 2)) || code.data_operand(search + 14) != input_ ||
        !code.matches(none, "A0 ?? ?? ?? ?? 84 C0 74 ?? 8B 8B ?? ?? 00 00 41") || !(enabled_ = code.data_operand(none + 1, 1))) {
        log("native: the game's gamepad read not found; the VR controllers do not play the game"); return false;
    }
    connected_ = *reinterpret_cast<const uint32_t *>(update + 2);
    live_ = this;
    if (connected_ > 0x4000 || !game::install(detour_, read, reinterpret_cast<void *>(&read_hook))) { live_ = nullptr; return false; }
    read_ = reinterpret_cast<Read>(detour_.trampoline);
    return true;
}
void VrPad::shutdown() {
    frame(nullptr);
    if (detour_.installed) game::remove(detour_);
    if (live_ == this) live_ = nullptr;
}
void VrPad::frame(const vr::Pad *pad) {
    if (!live_) return;
    const bool here = pad && pad->active, on = *reinterpret_cast<const uint8_t *>(enabled_) != 0;
    pad_ = here && on ? *pad : vr::Pad{};
    if (here && said_ != int(on)) {
        said_ = on;
        log(on ? "native: the VR controllers are the game's gamepad" : "native: the game's gamepad is off (its gamepad settings): the VR controllers do not play it");
    }
    const auto object = *reinterpret_cast<const uintptr_t *>(input_);
    if (!object || !pad_.active) return;
    used_ = true;
    if (auto &connected = *reinterpret_cast<uint8_t *>(object + connected_); !connected) connected = 1;
}
uint32_t __stdcall VrPad::read_hook(uint32_t user, State *state) {
    const auto result = read_(user, state);
    if (!live_ || (result && !live_->used_)) return result;
    const auto &p = live_->pad_;
    if (result) memset(state, 0, sizeof *state);   // (no real pad)
    const auto more = [](int16_t a, int16_t b) { return std::abs(int(a)) > std::abs(int(b)) ? a : b; };
    state->buttons |= p.buttons;
    for (unsigned i = 0; i < 2; ++i) {
        if (p.trigger[i] > state->trigger[i]) state->trigger[i] = p.trigger[i];
        state->left[i] = more(p.left[i], state->left[i]); state->right[i] = more(p.right[i], state->right[i]);
    }
    state->packet = ++live_->packets_;
    return 0;
}
}
