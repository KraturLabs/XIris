#pragma once
#include "protocol.hpp"
#include <array>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

namespace xi12::scene {
struct PoseData {
    uint64_t model = 0;
    Pose header{};
    std::vector<float> matrices;
    std::array<float, 3> position{};
};
} // namespace xi12::scene
