// The sun and moon's clock (src/native/celestial_time.hpp), offline: the continuous conversion over every millisecond of
// a Vana'diel day and the live switch's rule.
#include "celestial_time.hpp"
#include <cstdint>
#include <cstdio>
#include <initializer_list>

using xi12::native::celestial_switch_allowed;
using xi12::native::continuous_celestial_time;
int main() {
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    // The game's own conversion (its within-minute milliseconds divided by 60, not 40), as the guard rebuilds it.
    const auto stepped = [](uint32_t day_ms) { return (day_ms / 2400) * 3600 + ((day_ms % 2400) / 60) * 60; };
    int previous = -1, corrected = -1;
    uint32_t phases = 0, allowed = 0, widest_allowed = 0, widest_refused = 0;
    for (uint32_t ms = 0; ms < 3456000; ++ms) {
        const uint32_t stock = stepped(ms);
        // Every millisecond phase converts, to day_ms * 3/2, in steps of 1 or 2 ticks.
        if (!continuous_celestial_time(ms / 1000, ms % 1000, int(stock), corrected) || corrected != int(ms * 3 / 2) ||
            (previous >= 0 && (corrected - previous < 1 || corrected - previous > 2))) {
            std::printf("FAIL: phase %u (stock %u, continuous %d, previous %d)\n", ms, stock, corrected, previous);
            return 1;
        }
        previous = corrected;
        ++phases;
        // The switch rule: only in a game minute's first 60 ms, where both clocks agree within 90 ticks.
        const uint32_t apart = uint32_t(corrected) - stock;
        const bool ok = celestial_switch_allowed(ms);
        if (ok != (ms % 2400 < 60)) { std::printf("FAIL: switch rule at %u\n", ms); return 1; }
        if (ok) { ++allowed; if (apart > widest_allowed) widest_allowed = apart; }
        else if (apart > widest_refused) widest_refused = apart;
    }
    CHECK(phases == 3456000);
    CHECK(allowed == 1440 * 60);                      // 60 ms in each of the day's 1 440 game minutes
    CHECK(widest_allowed <= 90 && widest_allowed == 88);   // 59 ms: 88 ticks, 0.006 degrees of sun
    CHECK(widest_refused == 1258);                    // a mid-minute switch: up to the stock catch-up (1 260 ticks)
    // At a minute's start the two clocks are equal; after a 2.4 s gap (alt-tab, a hitch) a call can land mid-minute,
    // in a new minute, and must not switch there.
    for (uint32_t minute : {0u, 1u, 719u, 1439u}) {
        const uint32_t start = minute * 2400;
        CHECK(continuous_celestial_time(start / 1000, start % 1000, int(stepped(start)), corrected) && uint32_t(corrected) == stepped(start));
        CHECK(celestial_switch_allowed(start) && celestial_switch_allowed(start + 59) && !celestial_switch_allowed(start + 60));
        CHECK(!celestial_switch_allowed(start + 1200) && !celestial_switch_allowed(start + 2399));
    }
    // The exact 5 184 000-tick day and its wrap at 00:00; the timer's whole seconds wrap with it.
    int sentinel = -7;
    CHECK(!continuous_celestial_time(0, 1000, 0, sentinel) && sentinel == -7);   // milliseconds out of range
    CHECK(!continuous_celestial_time(0, 0, -1, sentinel) && !continuous_celestial_time(0, 0, 1, sentinel) && sentinel == -7);
    CHECK(continuous_celestial_time(3456, 0, 0, corrected) && corrected == 0);
    CHECK(continuous_celestial_time(3455, 999, 5182740, corrected) && corrected == 5183998);
    CHECK(3456000u * 3 / 2 == 5184000u);
    CHECK(celestial_switch_allowed((3456u % 3456) * 1000 + 30));   // 00:00:00.030 of the next day: a minute's start
    // Repeated days keep the original rate and phase, not an accumulating independent clock. Custom or held input
    // (anything but the ordinary stepped value) is never replaced.
    for (uint32_t day : {1u, 13u, 226980u}) {
        CHECK(continuous_celestial_time(day * 3456 + 2, 400, 3600, corrected) && corrected == 3600);
        CHECK(!continuous_celestial_time(day * 3456 + 2, 400, 9000, sentinel) && sentinel == -7);
        CHECK(!continuous_celestial_time(day * 3456 + 2, 460, 3600, sentinel) && sentinel == -7);   // a 60 ms step later
    }
    std::printf("celestial time: %u millisecond phases, monotonic 1/2-tick steps, exact 5184000-tick day, wrap/custom/invalid "
                "kept; switch only in a minute's first 60 ms (%u phases, at most %u ticks apart; mid-minute up to %u); %u checks passed\n",
                phases, allowed, widest_allowed, widest_refused, checks);
    return 0;
}
