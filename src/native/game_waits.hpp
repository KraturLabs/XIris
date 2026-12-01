#pragma once
// The game's waits counted in drawn frames, kept to the wall clock while XIris holds the game's time (game_time.cpp). Above
// the game's own 30 frames a second they would run out early: the connection timeout (FFXI-3001 after a few seconds of
// server silence), the logout's wait, the camera's collision refresh, the chat caret's and four menu cursors' blink.
// TrueFPS's findings and arithmetic (watchdog.h, caret.h; MIT, THIRD_PARTY_NOTICES.md); the clocks are in game_clock.hpp.
#include "client_discovery.hpp"
#include "game_clock.hpp"
#include <string>

namespace xi12::native {
struct GameWaitSites {
    uintptr_t watchdog = 0;        // the connection timeout counter, and the limit its poll gives up at
    uint32_t watchdog_limit = 0;
    bool shutdown = false;         // the logout's wait: app+0x24 counted down a frame while app+0x44 is 0xD
    uintptr_t camera_grace = 0;    // the camera's collision refresh countdown (set to 60)
    uintptr_t caret_timer = 0, caret_slot = 0;   // the chat caret: its draw's timer block and the object's slot
    struct Cursor { uintptr_t slot = 0, vtable = 0; uint32_t offset = 0; uint8_t width = 0; } cursors[4];
};
// Found once from the loaded client; `missing` lists what was not (each left as the game counts it).
void discover_game_waits(ClientText text, uintptr_t app_slot, GameWaitSites &out, std::string &missing);
// How many of the eight were found.
unsigned game_waits_found(const GameWaitSites &sites);

class GameWaits {
public:
    // Every frame, with the frame's wall-clock seconds.
    void frame(const GameWaitSites &sites, uintptr_t app_slot, double seconds);
private:
    WaitClock watchdog_{};
    PacedCountdown shutdown_{}, grace_{};
    PhaseClock caret_{};
    struct CursorClock { uintptr_t object = 0; PhaseClock clock{}; } cursors_[4];
};
}
