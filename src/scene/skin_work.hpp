#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace xi12::scene {
using SkinWork = std::array<uint32_t, 4>;
inline std::vector<SkinWork> skin_work(Mesh h, const uint16_t *words, const uint16_t *remap,
                                      const uint16_t *duplicate, uint32_t &required_bones) {
    const auto unique = h.one + h.two;
    const auto vertices = unique + h.duplicates;
    const uint32_t source_bytes = h.one * 24 + h.two * 56;
    // The game remap covers the 7-bit word index. Packet import can supply
    // just the prefix referenced by this mesh.
    const uint32_t remap_count = h.remaps;
    std::vector<SkinWork> work;
    work.reserve(vertices * (1 + h.mirrored));
    for (uint32_t mirror = 0; mirror <= h.mirrored; mirror++)
        for (uint32_t v = 0; v < vertices; v++) {
            uint32_t ix = v < unique ? v : duplicate[v - unique];
            if (ix >= unique)
                throw std::runtime_error("Invalid duplicate vertex");
            auto bone = [&](uint32_t word) {
                uint32_t b = (words[ix * 2 + word] >> (mirror * 7)) & 127;
                if (remap_count) {
                    if (b >= remap_count)
                        throw std::runtime_error("Invalid bone remap");
                    b = remap[b];
                }
                required_bones = (std::max)(required_bones, b + 1);
                return b * 64;
            };
            uint32_t first = bone(0), second = ix < h.one ? first : bone(1);
            uint32_t offset = mirror * source_bytes + (ix < h.one ? ix * 24 : h.one * 24 + (ix - h.one) * 56);
            uint32_t kind = ix < h.one ? 0 : (v < unique ? 1 + mirror : 3 + mirror);
            work.push_back({offset, first, second, kind});
        }
    return work;
}
} // namespace xi12::scene
