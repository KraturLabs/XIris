#pragma once
// The shadow maps' axes from the light (look_maps.cpp): across (the maps' x), up (y), `toward` the light (z), each of
// unit length. The game's sun and moon travel a circle through east and west (world +-x), whatever XIris tilts it by,
// so x x toward is that circle's own axis: as the light moves along its path the maps' columns stay where they are in
// the world and only the rows move, as fast as the light does. (Straight up as the guide turned the whole grid round
// the light, near noon on XIris's 15 degree tilt four times as fast as the light, and every shadow edge crawled.)
// Within about 8 degrees of east or west, where there is no sun to speak of, straight up is the guide instead.
#include <cmath>

namespace xi12::look {
inline void map_axes(const float toward[3], float across[3], float up[3]) {
    const bool low = std::fabs(toward[0]) >= 0.99f;
    const float guide[3] = {low ? 0.f : 1.f, low ? 1.f : 0.f, 0.f};
    across[0] = guide[1] * toward[2] - guide[2] * toward[1];
    across[1] = guide[2] * toward[0] - guide[0] * toward[2];
    across[2] = guide[0] * toward[1] - guide[1] * toward[0];
    const float length = std::sqrt(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]);
    for (int i = 0; i < 3; ++i)
        across[i] /= length;
    up[0] = toward[1] * across[2] - toward[2] * across[1];
    up[1] = toward[2] * across[0] - toward[0] * across[2];
    up[2] = toward[0] * across[1] - toward[1] * across[0];
}
}
