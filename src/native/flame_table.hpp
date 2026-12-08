#pragma once
// Flame-first lamps (look's lamps_flames, a trial): which placed pictures of the zones' scenery are a flame or a lamp,
// the light the game gives each kind where it lights it, and the light a lamp gives by the size its picture is drawn at.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace xi12::native {
// A kind of placed picture: what it shows and its folder (four characters each, as the zone's data names them: a zero
// byte written '_', any other unprintable byte '?'), whether it is a picture sheet, and the light the game gives it
// where it lights it, from the scenery light by it in the zones' files: the median reach and power of its lit places
// in the whole game (two or more; else 0), and their median colour (its strongest part as 1), else that of the lit
// places of every kind painted with its texture (else 0). A texture's other kinds are no guide to reach and power: a
// house's hearth and a dungeon's torch are painted with one flame.
// shortcut: the file's power as it stands; the game scales a light's power by a ratio of its own while it runs (0.5 to
// 1.4 seen), read that ratio from the zone's lit lamps if a dark lamp's light looks wrong beside them.
struct FlameKindName { char name[9]; uint8_t sheet; float reach, power, colour[3]; };
inline constexpr FlameKindName kFlameKinds[]{
#include "flame_table.inl"
};
// Whether a placed picture is a flame or a lamp, by that list (the whole game's zone files, sorted by eye and checked
// by photographs in the game: fires, torches, candles, lanterns and their glows; not smoke, water, crystals, windows,
// magic or lava); null: it is not.
inline const FlameKindName *flame_kind_of(uint32_t shown, bool sheet, uint32_t folder) {
    char key[8];
    for (unsigned i = 0; i < 8; ++i) {
        const auto c = uint8_t(((i < 4 ? shown : folder) >> (8 * (i % 4))) & 255);
        key[i] = !c ? '_' : c >= 32 && c < 127 ? char(c) : '?';
    }
    const auto less = [](const FlameKindName &k, const FlameKindName &o) {
        const int c = std::memcmp(k.name, o.name, 8);
        return c < 0 || (!c && k.sheet < o.sheet);
    };
    FlameKindName want{};
    std::memcpy(want.name, key, 8);
    want.sheet = sheet;
    const auto found = std::lower_bound(std::begin(kFlameKinds), std::end(kFlameKinds), want, less);
    return found != std::end(kFlameKinds) && !less(want, *found) ? found : nullptr;
}
inline bool flame_is_lamp(uint32_t shown, bool sheet, uint32_t folder) { return flame_kind_of(shown, sheet, folder) != nullptr; }
// A lamp's light by the size its picture is drawn at, for a kind the game lights nowhere, in the game's units (the largest picture of the lamp, measured
// from the game's own draws as the box round their corners: a glow's whole card, clear rim and all; Upper Jeuno's
// street lamps 7.2, Southern San d'Oria's 4.7): its reach and its power, in the game's own measures for a light. At a
// middle lamp (5 units) it is the game's own middle light (reach 8, power 6: the game gives Upper Jeuno's street lamps
// reach 6 and power 8, Southern San d'Oria's 3 to 6 and 6 to 8); power grows with the square root of the size and
// reach with its cube root. Sizes count from 0.3 to 16 units: larger pictures are surfaces, not lamps.
inline constexpr float kMiddleLamp = 5.f;
inline void lamp_of_size(float size, float &reach, float &power) {
    const float s = std::clamp(std::isfinite(size) ? size : kMiddleLamp, 0.3f, 16.f) / kMiddleLamp;
    power = 6.f * std::sqrt(s);
    reach = 8.f * std::cbrt(s);
}
}
