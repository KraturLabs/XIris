#pragma once
#include "game.hpp"
#include <cstdint>
#include <vector>

namespace xi12::native {
// The game draws every one of its windows (chat, party list, menus) through one routine, and each window's menu data
// names it ("menu    logwindo"). The headset's own HUD replaces some of them: those are left out of the headset's menu
// panel while they are named in `hide`. The desktop's picture and the game itself are unchanged.
class UiWindows {
public:
    enum Part : uint32_t { Party = 1, Target = 2, Cast = 4, Chat = 8, Buffs = 16, Compass = 32, Network = 64 };
    ~UiWindows() { shutdown(); }
    // `between`: called before the hidden state changes (draws the owner holds back belong to the window before).
    bool init(void *owner, void (*between)(void *));
    void shutdown();
    void hide(uint32_t parts) { hide_ = parts; }
    bool hidden() const { return hidden_; }
    bool inside() const { return depth_ != 0; }
private:
    static void __fastcall draw_hook(uintptr_t window, void *);
    static void __cdecl compass_hook();
    template<class F> void scope(uint32_t part, F draw);
    uint32_t part_of(uintptr_t window);
    using Draw = void (__fastcall *)(uintptr_t, void *);
    static UiWindows *live_;
    static Draw draw_;   // the game's routine (also when ours is gone and someone else's hook keeps our jump)
    game::Detour detour_;
    std::vector<uintptr_t> compass_calls_;   // the compass and the clock under it: no window, a routine of their own
    uintptr_t compass_ = 0;
    void *owner_ = nullptr;
    void (*between_)(void *) = nullptr;
    uint32_t hide_ = 0, depth_ = 0;
    bool hidden_ = false;
    char seen_[96][8]{};   // names already in the log
    unsigned seen_count_ = 0;
};
}
