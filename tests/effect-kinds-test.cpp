// Which of the game's effects give light (src/native/effect_kinds.hpp), offline: spells and abilities as before, and a
// synthesis (issue 136) by its crystal effect.
#include "effect_kinds.hpp"
#include <cstdio>
#include <initializer_list>

using namespace xi12::native;
int main() {
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    const uint32_t cris = effect_tag("cris"), other = effect_tag("aura");
    CHECK(cris == 0x73697263u);   // as the game's memory holds it: 'c' 'r' 'i' 's'
    // Weapon skills, magic, job abilities, monsters' moves and pets' abilities light, wherever they came from.
    for (const uint32_t kind : {3u, 4u, 6u, 11u, 13u}) {
        CHECK(effect_light_kind(kind, 0) == kind);
        CHECK(effect_light_kind(kind, cris) == kind);
    }
    // Melee, ranged shots and items do not, even from the crystal effect.
    for (const uint32_t kind : {1u, 2u, 5u, 7u}) CHECK(effect_light_kind(kind, cris) == 0);
    // A synthesis: no action, from the crystal effect.
    CHECK(effect_light_kind(0, cris) == effect_kind_crafting);
    // Effects with no action from anywhere else (weather, scenery, a weapon's glow) stay dark, as before.
    CHECK(effect_light_kind(0, other) == 0);
    CHECK(effect_light_kind(0, 0) == 0);
    std::printf("effect kinds: %u checks passed\n", checks);
    return 0;
}
