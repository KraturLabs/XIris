// Which of the game's effects give light (effect_lights.inl), apart from the game, so the rule is checked offline
// (tests/effect-kinds-test.cpp).
#pragma once
#include <cstdint>

namespace xi12::native {

// A resource's four-character name as the game keeps it at +0x20 (the first character in the low byte).
constexpr uint32_t effect_tag(const char (&name)[5]) {
    return uint32_t(uint8_t(name[0])) | uint32_t(uint8_t(name[1])) << 8 | uint32_t(uint8_t(name[2])) << 16 | uint32_t(uint8_t(name[3])) << 24;
}
// Crafting's own kind (the game's action kinds stop at 13).
constexpr uint32_t effect_kind_crafting = 0x100;

// The light an effect element gives: `action` its action's kind (0 none), `top` the name of the top resource of the data
// file its generator came from (0 unread). Weapon skills 3, magic 4, job abilities 6, monsters' moves 11 and pets'
// abilities 13 light; melee 1, ranged 2 and items 5 do not. A synthesis has no action: every piece of it, whatever the
// outcome (success, high quality, a break) and the crystal, comes from the game's crystal effect, whose top resource is
// `cris` (seen on the local client, December 9, 2026), so it lights as crafting.
constexpr uint32_t effect_light_kind(uint32_t action, uint32_t top) {
    if (action == 3 || action == 4 || action == 6 || action == 11 || action == 13) return action;
    return !action && top == effect_tag("cris") ? effect_kind_crafting : 0;
}

}  // namespace xi12::native
