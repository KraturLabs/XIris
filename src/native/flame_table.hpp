#pragma once
// Flame-first lamps (look's lamps_flames, a trial): which placed pictures of the zones' scenery are a flame or a lamp,
// and the light a lamp gives by the size its picture is drawn at.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace xi12::native {
// A kind of placed picture: what it shows and its folder (four characters each, as the zone's data names them: a zero
// byte written '_', any other unprintable byte '?'), and whether it is a picture sheet.
struct FlameKindName { char name[9]; uint8_t sheet; };
inline constexpr FlameKindName kFlameKinds[]{
#include "flame_table.inl"
};
// Whether a placed picture is a flame or a lamp, by that list (the whole game's zone files, sorted by eye and checked
// by photographs in the game: fires, torches, candles, lanterns and their glows; not smoke, water, crystals, windows,
// magic or lava).
inline bool flame_is_lamp(uint32_t shown, bool sheet, uint32_t folder) {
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
    return std::binary_search(std::begin(kFlameKinds), std::end(kFlameKinds), want, less);
}
// A lamp's light by the size its picture is drawn at, in the game's units (the largest picture of the lamp, measured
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
