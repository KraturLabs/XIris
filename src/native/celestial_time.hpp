#pragma once
#include <cstdint>

namespace xi12::native {

// Stock authoritative seconds + fractional milliseconds, not a new clock.
// One Vana'diel day is 3456 real seconds / 5184000 celestial ticks. The
// admitted stock conversion divides its within-minute milliseconds by 60
// instead of 40, then catches up at each 2400-ms game-minute boundary.
// Only replace an input proven to be that ordinary conversion; custom clocks,
// cutscenes and diagnostic overrides retain their original argument.
inline bool continuous_celestial_time(uint32_t seconds, uint32_t milliseconds,
    int original, int &result) {
    if (milliseconds >= 1000)
        return false;
    const auto day_ms = (seconds % 3456) * 1000 + milliseconds;
    const auto stock = (day_ms / 2400) * 3600 + ((day_ms % 2400) / 60) * 60;
    if (original < 0 || uint32_t(original) != stock)
        return false;
    result = int(day_ms * 3 / 2);
    return true;
}

// The live switch: a change of the smoothing takes effect only on a call in a game minute's first 60 ms, where
// the stepped and the continuous values differ by at most 88 ticks (0.006 degrees of sun), never merely because a new
// minute began (after a 2.4 s gap the first call can fall anywhere in the minute, up to 1260 ticks apart). day_ms: the
// milliseconds into the Vana'diel day, ((seconds % 3456) * 1000 + milliseconds) as above.
inline bool celestial_switch_allowed(uint32_t day_ms) {
    return day_ms % 2400 < 60;
}

} // namespace xi12::native
