// Which of the game's effects give light, in which of Effect Lighting's groups, and whose they are (effect_lights.inl),
// apart from the game, so the rules are checked offline (tests/effect-kinds-test.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace xi12::native {

// A resource's four-character name as the game keeps it at +0x20 (the first character in the low byte).
constexpr uint32_t effect_tag(const char (&name)[5]) {
    return uint32_t(uint8_t(name[0])) | uint32_t(uint8_t(name[1])) << 8 | uint32_t(uint8_t(name[2])) << 16 | uint32_t(uint8_t(name[3])) << 24;
}

// Effect Lighting's groups, each with its own strength (LookOptions: spell_light, ability_light, skill_light,
// monster_light, pet_light, item_light, craft_light, weapon_light).
enum EffectGroup : uint32_t { EffectNone, EffectSpells, EffectAbilities, EffectSkills, EffectMonsters, EffectPets, EffectItems,
                              EffectCrafting, EffectGlows, EffectGroups };

constexpr bool effect_chain_has(const uint32_t *chain, size_t links, uint32_t tag) {
    for (size_t i = 0; i < links; ++i) if (chain[i] == tag) return true;
    return false;
}
// The group of an effect element: `action` its script's action kind (0: none or no script), `chain` the names from its
// generator up to the top resource of its data file (the top last), `glow` a looping glow on gear (an `aura` folder in a
// script without an action: Relic, Mythic and Empyrean weapons; the game's data has `aura` folders in weapon files only),
// `pet` the script's caster or target a pet or trust, `script` the name of the script running it (0: none or unread).
// The action kinds (the game's): weapon skills 3, magic 4, items 5, job abilities 6, monsters' moves 11, pets' abilities
// 13, Dancer 14, Rune Fencer 15; melee 1 and ranged 2 give none. Without an action: a synthesis (its crystal effect's top,
// `cris`, whatever the outcome), the circle under a caster before the spell's own script runs (`syst`'s casting
// folders), the sparkles and numbers of a cure (`damv`'s, run by the scripts `curv` and `misv`; seen in play December 9,
// 2026: the folders are the script's, not the pieces'), a pet's or trust's arrival.
constexpr EffectGroup effect_group(uint32_t action, const uint32_t *chain, size_t links, bool glow, bool pet, uint32_t script = 0) {
    const uint32_t top = links ? chain[links - 1] : 0;
    if ((!action || action == 5) && top == effect_tag("cris")) return EffectCrafting;
    switch (action) {
    case 4: return EffectSpells;
    case 6: case 14: case 15: return EffectAbilities;
    case 3: return EffectSkills;
    case 11: return EffectMonsters;
    case 13: return EffectPets;
    case 5: return EffectItems;
    case 0: break;
    default: return EffectNone;
    }
    if (glow) return EffectGlows;
    if (top == effect_tag("syst"))
        for (const uint32_t dir : { effect_tag("neri"), effect_tag("ner3"), effect_tag("ner4"), effect_tag("ner5"), effect_tag("nrao"),
                                    effect_tag("fath"), effect_tag("geom") })
            if (effect_chain_has(chain, links, dir)) return EffectSpells;
    if (top == effect_tag("damv") && (script == effect_tag("curv") || script == effect_tag("misv"))) return EffectSpells;
    return pet ? EffectPets : EffectNone;
}

// Whose an effect is, from its caster's entity index: `player` yours (UINT32_MAX: not known), `players`..`players_end`
// the client's players (0, 0: not known).
enum EffectWho : uint32_t { WhoUnknown, WhoMine, WhoPlayers, WhoOthers, WhoPets };
constexpr EffectWho effect_who(uint32_t index, uint32_t player, uint32_t players, uint32_t players_end) {
    if (index == UINT32_MAX || !players_end) return WhoUnknown;
    if (index == player) return WhoMine;
    if (index >= players && index < players_end) return WhoPlayers;
    return index >= players_end ? WhoPets : WhoOthers;
}
// Whether it lights with "your", "other players'" and "monsters' and NPCs'" effects on or off. A pet's or trust's
// owner is not read: theirs light while yours or other players' do. What is not known lights.
constexpr bool effect_who_lights(EffectWho who, bool mine, bool players, bool others) {
    return who == WhoMine ? mine : who == WhoPlayers ? players : who == WhoOthers ? others : who == WhoPets ? mine || players : true;
}

}  // namespace xi12::native
