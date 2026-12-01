#pragma once
// Which of a frame's casters go to the sun's helper, apart
// from D3D12 so it can be tested offline (tests/sun-casters-test.cpp); RtAssets::publish_sun uses it.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace xi12::native {
// Keeps every opaque caster and, in what is left of `cap`, the cut-outs nearest first (`distance`, `cutout`); with more
// opaque casters than `cap` (never seen in a census), only the nearest of those. The kept ones stay in their order, so
// a camera move alone does not reorder them. Returns how many were left out; when all fit, nothing is compared or
// moved. `scratch`: the caller's, kept between frames.
template <class Caster> size_t keep_sun_casters(std::vector<Caster> &casters, size_t cap, std::vector<float> &scratch) {
    size_t opaque = 0;
    for (const Caster &c : casters) opaque += !c.cutout;
    const bool over = opaque > cap;   // the contenders for the room: the cut-outs, or the opaque ones when over
    const size_t room = over ? cap : cap - opaque, contenders = over ? opaque : casters.size() - opaque;
    if (contenders <= room) return 0;
    // The room-th nearest contender's distance: the nearer ones stay, and of those at that very distance as many as fit.
    float limit = 0;
    size_t ties = 0;
    if (room) {
        scratch.clear();
        for (const Caster &c : casters)
            if (c.cutout != over) scratch.push_back(c.distance);
        std::nth_element(scratch.begin(), scratch.begin() + ptrdiff_t(room - 1), scratch.end());
        limit = scratch[room - 1];
        ties = room - size_t(std::count_if(scratch.begin(), scratch.begin() + ptrdiff_t(room - 1), [&](float d) { return d < limit; }));
    }
    size_t kept = 0;
    for (size_t i = 0; i < casters.size(); ++i) {
        const Caster &c = casters[i];
        bool keep = !over;   // a non-contender: an opaque caster, unless they are the contenders
        if (c.cutout != over) {
            keep = room && (c.distance < limit || (c.distance == limit && ties));
            if (keep && c.distance == limit) --ties;
        }
        if (keep) casters[kept++] = c;
    }
    const size_t left = casters.size() - kept;
    casters.erase(casters.begin() + ptrdiff_t(kept), casters.end());
    return left;
}
} // namespace xi12::native
