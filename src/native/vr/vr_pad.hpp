#pragma once
#include "game.hpp"
#include "../../vr/transport.hpp"
#include <cstdint>

namespace xi12::native {
// The VR controllers as the game's gamepad. The game reads a pad through one routine of its own (its XInput read), once
// it has seen a pad connected: while the headset's controllers are there, that answer is yes and their state is added to
// the read. A real pad keeps working beside them, the game's own gamepad settings say what the buttons do, and with its
// gamepad switched off nothing happens. Nothing is sent or written anywhere else.
class VrPad {
public:
    ~VrPad() { shutdown(); }
    bool init();
    void shutdown();
    void frame(const vr::Pad *pad);   // once a frame; null: no controllers
private:
    struct State { uint32_t packet; uint16_t buttons; uint8_t trigger[2]; int16_t left[2], right[2]; };   // XINPUT_STATE
    static_assert(sizeof(State) == 16);
    using Read = uint32_t (__stdcall *)(uint32_t user, State *);
    static uint32_t __stdcall read_hook(uint32_t user, State *);
    static VrPad *live_;
    static Read read_;
    game::Detour detour_;
    uintptr_t input_ = 0;              // the game's input object (a global's address)
    uintptr_t enabled_ = 0;            // its "gamepad on" setting (a byte)
    uint32_t connected_ = 0;           // in it: a byte, a pad for the XInput read is connected
    vr::Pad pad_{};
    uint32_t packets_ = 0;
    bool used_ = false;                // the controllers have played: the read answers from then on, if only "nothing pressed"
    int said_ = -1;
};
}
