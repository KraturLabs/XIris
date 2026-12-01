#pragma once
#include "client_discovery.hpp"

namespace xi12::native {
// With its gamepad on and none connected, the game searches for one every 91 frames and stands still for a quarter of a second
// each time. Here that search only runs when an input device was plugged in or out since the last one. Its two other searches
// (at the start and from its settings) are left alone.
class PadSearch {
public:
    ~PadSearch() { shutdown(); }
    void init();
    void shutdown();
    void frame();   // once a frame
private:
    using Search = void (__thiscall *)(void *input);
    static void __fastcall hook(void *input, void *);
    static PadSearch *live_;
    static Search search_;
    PadSearchCall site_{};
    uint64_t devices_ = 0;   // what was plugged in at the last search; 0: search at the next call
};
}
