#include "ui_windows.hpp"
#include "client_discovery.hpp"
#include "xi.hpp"
#include <cstring>

namespace xi12::native {
UiWindows *UiWindows::live_ = nullptr;
UiWindows::Draw UiWindows::draw_ = nullptr;
namespace {
// Offsets inside the game's window (CTkMenuCtrlData) and menu data (CTkMenuData) objects: its menu data, the name
// there, and the window's rectangle (left, top, right, bottom). The names' own "menu    " prefix is checked at each read.
constexpr uintptr_t menu_data = 4, menu_name = 0x46, window_rect = 0x3A;
struct Named { char name[9]; uint32_t part; };
constexpr Named parts[] = {
    {"partywin", UiWindows::Party}, {"targetwi", UiWindows::Target}, {"casttime", UiWindows::Cast},
    {"logwindo", UiWindows::Chat}, {"logwin2 ", UiWindows::Chat},
    {"buff    ", UiWindows::Buffs}, {"netstat ", UiWindows::Network}};
bool redirect(uintptr_t site, uintptr_t to) { const auto relative = uint32_t(to - site - 5); return game::write_code(site + 1, &relative, sizeof relative); }
}
bool UiWindows::init(void *owner, void (*between)(void *)) {
    const auto code = ClientText::loaded(reinterpret_cast<uintptr_t>(GetModuleHandleW(L"FFXiMain.dll")));
    // The routine, and the one call of it: the game's window loop (by priority, hidden windows left out).
    const auto draw = code.find("83 EC 24 53 55 56 57 8B E9 E8 ?? ?? ?? ?? 66 8B 45 56 33 FF 66 3B C7 7E 05 48 66 89 45 56 A1");
    const auto loop = code.find("8B F0 85 F6 74 1D 38 5E 60 75 18 8B CF E8 ?? ?? ?? ?? 84 C0 74 06 F6 46 34 40 74 07 8B CE E8");
    if (!draw || !loop || code.branch(loop + 30) != draw) {
        log("native: the game's window routine not found; its HUD stays on the headset's menu panel"); return false;
    }
    owner_ = owner; between_ = between; live_ = this;
    if (!game::install(detour_, draw, reinterpret_cast<void *>(&draw_hook))) { live_ = nullptr; return false; }
    draw_ = reinterpret_cast<Draw>(detour_.trampoline);
    compass_ = code.find("8B 0D ?? ?? ?? ?? 85 C9 74 1E E8 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 3C 01 74 0B 8B 0D ?? ?? ?? ?? E9");
    for (auto at = code.start; compass_ && at + 5 <= code.start + code.size; ++at)
        if (*reinterpret_cast<const uint8_t *>(at) == 0xe8 && code.branch(at) == compass_) compass_calls_.push_back(at);
    if (compass_calls_.empty() || compass_calls_.size() > 4) { compass_calls_.clear(); log("native: the game's compass routine not found; the compass stays on the headset's menu panel"); }
    for (auto site : compass_calls_) redirect(site, reinterpret_cast<uintptr_t>(&compass_hook));
    return true;
}
void UiWindows::shutdown() {
    for (auto site : compass_calls_)
        if (site + 5 + *reinterpret_cast<const uint32_t *>(site + 1) == reinterpret_cast<uintptr_t>(&compass_hook)) redirect(site, compass_);
    compass_calls_.clear();
    if (detour_.installed) game::remove(detour_);
    if (live_ == this) live_ = nullptr;
}
uint32_t UiWindows::part_of(uintptr_t window) {
    const auto data = *reinterpret_cast<const uintptr_t *>(window + menu_data);
    if (!data) return 0;
    const auto *name = reinterpret_cast<const char *>(data + menu_name);
    if (memcmp(name, "menu    ", 8)) return 0;
    name += 8;
    bool known = false;
    for (unsigned i = 0; i < seen_count_ && !known; ++i) known = !memcmp(seen_[i], name, 8);
    if (!known && seen_count_ < 96) {
        memcpy(seen_[seen_count_++], name, 8);
        int16_t r[4]; memcpy(r, reinterpret_cast<const void *>(window + window_rect), sizeof r);
        log("native: game window '%.8s' at %d,%d .. %d,%d", name, r[0], r[1], r[2], r[3]);
    }
    for (const auto &p : parts) if (!memcmp(p.name, name, 8)) return p.part;
    return !memcmp(name, "ptw", 3) && name[3] >= '0' && name[3] <= '9' && name[4] == ' ' ? Party : 0;   // (an alliance's lists)
}
template<class F> void UiWindows::scope(uint32_t part, F draw) {
    const bool was = hidden_, now = (part & hide_) != 0;
    if (now != was) { between_(owner_); hidden_ = now; }
    ++depth_;
    draw();
    --depth_;
    if (now != was) { between_(owner_); hidden_ = was; }
}
void __fastcall UiWindows::draw_hook(uintptr_t window, void *) {
    if (!live_) { draw_(window, nullptr); return; }
    live_->scope(live_->part_of(window), [&] { draw_(window, nullptr); });
}
void __cdecl UiWindows::compass_hook() {
    auto &s = *live_;
    s.scope(Compass, [&] { reinterpret_cast<void (__cdecl *)()>(s.compass_)(); });
}
}
