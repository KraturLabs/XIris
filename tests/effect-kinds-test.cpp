// Which of the game's effects give light, in which group, and whose (src/native/effect_kinds.hpp), offline.
#include "effect_kinds.hpp"
#include <cstdio>
#include <initializer_list>

using namespace xi12::native;
int main() {
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    CHECK(effect_tag("cris") == 0x73697263u);   // as the game's memory holds it: 'c' 'r' 'i' 's'
    const uint32_t spell[]{ effect_tag("main"), effect_tag("bers"), effect_tag("2850") };
    const auto group = [&](uint32_t action, std::initializer_list<uint32_t> chain, bool glow = false, bool pet = false, uint32_t script = 0) {
        return effect_group(action, chain.begin(), chain.size(), glow, pet, script);
    };
    // Each action kind's group, wherever it came from; Dancer and Rune Fencer with job abilities.
    const struct { uint32_t action; EffectGroup group; } actions[]{ { 4, EffectSpells }, { 6, EffectAbilities }, { 14, EffectAbilities },
        { 15, EffectAbilities }, { 3, EffectSkills }, { 11, EffectMonsters }, { 13, EffectPets }, { 5, EffectItems } };
    for (const auto &a : actions) {
        CHECK(effect_group(a.action, spell, 3, false, false) == a.group);
        CHECK(effect_group(a.action, spell, 3, true, true) == a.group);   // (an action's own group, glow or pet aside)
    }
    // Melee and ranged give none; neither does a kind the game has not used.
    for (const uint32_t action : { 1u, 2u, 7u, 12u, 16u }) CHECK(effect_group(action, spell, 3, false, true) == EffectNone);
    // A synthesis, every outcome: the crystal effect's top, with no action or the item's.
    CHECK(group(0, { effect_tag("ednn"), effect_tag("cris") }) == EffectCrafting);
    CHECK(group(5, { effect_tag("loop"), effect_tag("cris") }) == EffectCrafting);
    CHECK(group(4, { effect_tag("loop"), effect_tag("cris") }) == EffectSpells);
    // A glow on gear; a casting circle; a cure's sparkles and numbers; a pet's or trust's arrival.
    CHECK(group(0, { effect_tag("lop0"), effect_tag("aura"), effect_tag("60hm") }, true) == EffectGlows);
    CHECK(group(0, { effect_tag("ner2"), effect_tag("neri"), effect_tag("effe"), effect_tag("syst") }) == EffectSpells);
    CHECK(group(0, { effect_tag("nefa"), effect_tag("fath"), effect_tag("effe"), effect_tag("syst") }, false, true) == EffectSpells);
    CHECK(group(0, { effect_tag("p001"), effect_tag("damv") }, false, false, effect_tag("curv")) == EffectSpells);
    CHECK(group(0, { effect_tag("p001"), effect_tag("damv") }, false, false, effect_tag("misv")) == EffectSpells);
    CHECK(group(0, { effect_tag("p001"), effect_tag("damv") }, false, true, effect_tag("curv")) == EffectSpells);   // (a pet's cure)
    CHECK(group(0, { effect_tag("cst0"), effect_tag("ban_") }, false, true) == EffectPets);
    // Everything else with no action stays dark: hits in `syst`, damage numbers, scenery, a placeholder.
    CHECK(group(0, { effect_tag("hit0"), effect_tag("effe"), effect_tag("syst") }) == EffectNone);
    CHECK(group(0, { effect_tag("p001"), effect_tag("damv") }, false, false, effect_tag("damn")) == EffectNone);
    CHECK(group(0, { effect_tag("umi1"), effect_tag("effe") }) == EffectNone);
    CHECK(effect_group(0, nullptr, 0, false, false) == EffectNone);

    // Whose: you at 0x412, players 0x400 to 0x6ff.
    CHECK(effect_who(0x412, 0x412, 0x400, 0x700) == WhoMine);
    CHECK(effect_who(0x413, 0x412, 0x400, 0x700) == WhoPlayers);
    CHECK(effect_who(0x123, 0x412, 0x400, 0x700) == WhoOthers);
    CHECK(effect_who(0x712, 0x412, 0x400, 0x700) == WhoPets);
    CHECK(effect_who(UINT32_MAX, 0x412, 0x400, 0x700) == WhoUnknown);
    CHECK(effect_who(0x412, 0x412, 0, 0) == WhoUnknown);   // (the client's ranges not found)
    for (const bool mine : { false, true })
        for (const bool players : { false, true })
            for (const bool others : { false, true }) {
                CHECK(effect_who_lights(WhoMine, mine, players, others) == mine);
                CHECK(effect_who_lights(WhoPlayers, mine, players, others) == players);
                CHECK(effect_who_lights(WhoOthers, mine, players, others) == others);
                CHECK(effect_who_lights(WhoPets, mine, players, others) == (mine || players));
                CHECK(effect_who_lights(WhoUnknown, mine, players, others));
            }
    std::printf("effect kinds: %u checks passed\n", checks);
    return 0;
}
