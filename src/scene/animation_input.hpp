#pragma once
#include "animation.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace xi12::scene {
namespace animation_input {
template <class T> T read(uint32_t address) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void *>(address), sizeof value);
    return value;
}
inline uint32_t rd(uint32_t address) { return read<uint32_t>(address); }
inline uint32_t resident(uint32_t handle, uint32_t manager) {
    if (!handle)
        return 0;
    if (handle < manager + 8 || handle > manager + 0x40004)
        throw std::runtime_error("Motion resource handle outside verified table");
    auto raw = rd(handle);
    if (!raw || (raw >= manager + 8 && raw <= manager + 0x40004))
        return 0;
    auto owner = raw;
    for (unsigned depth = 0; rd(owner + 0x28); depth++) {
        auto next = rd(rd(owner + 0x28));
        if (next == owner)
            break;
        if (!next || depth == 31)
            throw std::runtime_error("Motion resource ownership differs");
        owner = next;
    }
    return rd(owner + 0x1c) == 0 ? raw : 0;
}

inline uint32_t clip_size(uint32_t raw) {
    auto tracks = read<uint16_t>(raw + 0x32), frames = read<uint16_t>(raw + 0x34);
    if (!tracks || tracks > 2048 || !frames || frames > 32767)
        throw std::runtime_error("Unsupported motion resource dimensions");
    uint32_t bytes = 0x3a + tracks * 84;
    for (unsigned i = 0; i < tracks; i++)
        for (unsigned j = 0; j < 10; j++) {
            unsigned offset = j < 4 ? 4 + j * 4 : j < 7 ? 36 + (j - 4) * 4 : 60 + (j - 7) * 4;
            auto index = rd(raw + 0x3a + i * 84 + offset) & 0x7fffffffu;
            if (index > 1024 * 1024)
                throw std::runtime_error("Motion channel offset differs");
            if (index)
                bytes = (std::max)(bytes, 0x3a + (index + frames + 1) * 4);
        }
    if (bytes > 4 * 1024 * 1024)
        throw std::runtime_error("Motion clip exceeds packet limit");
    return bytes;
}

inline Animation body(uint32_t actor, uint32_t bones, uint32_t frame) {
    Animation input{frame, bones, 0, 0};
    std::memcpy(input.position, reinterpret_cast<const void *>(actor + 0x678), 12);
    std::memcpy(input.direction, reinterpret_cast<const void *>(actor + 0x688), 12);
    input.scale[0] = read<float>(actor + 0x698);
    input.scale[1] = read<float>(actor + 0x6a0);
    input.scale[2] = read<float>(actor + 0x69c);
    return input;
}

// Where the game's per-actor draw step puts the body (0x100CC838 and 0x100CCC0A in build 0x6A7297F5; checked in
// the loaded client by discover_actor_placement): a body a scripted placement holds takes the matrix published
// at actor +0x5F8 as it is; unless the entity's placement flags say otherwise, a dead body (entity status 2 or
// 3) or one in a seat class other than 3 (actor +0x878) is laid on the ground; otherwise none (the body state).
// The ground direction is read as the game's latest pose used it, as head-look is (LookInput::steps).
inline std::optional<std::array<float, 16>> body_placement(uint32_t actor, const Animation &input, bool verified) {
    const auto held = rd(actor + 0x5f8);
    const auto entity = rd(actor + 0x70);
    const auto flags = entity ? rd(entity + 0x120) : 0;
    const auto flags2 = entity ? rd(entity + 0x128) : 0;
    const auto state = entity ? rd(entity + 0x170) : 0;
    const auto selector = read<int8_t>(actor + 0x878);
    const bool upright = ((flags2 >> 14) | (flags >> 21) | (flags >> 20)) & 1;
    const bool ground = !upright && ((selector > 0 && selector != 3) || state == 2 || state == 3);
    if (!held && !ground)
        return std::nullopt;
    if (!verified)
        throw std::runtime_error("Independent animation: unverified body adjustment");
    std::array<float, 16> m;
    if (held) {
        std::memcpy(m.data(), reinterpret_cast<const void *>(held), sizeof m);
        return m;
    }
    float smoothed[3];
    std::memcpy(smoothed, reinterpret_cast<const void *>(actor + 0x82c), sizeof smoothed);
    return animation_ground_root(input, smoothed);
}

// A queue node whose sample method (vtable +0x38) is the queue base class's `ret 10h` adds nothing to the pose
// (CYyMoveBlendQue in build 0x6A7297F5); it still counts as a node of its slot (the next-weight rule and the blend
// slot's weight). Checked on the instruction itself, so no class address is needed.
inline bool empty_sample(uint32_t method) {
    return read<uint8_t>(method) == 0xc2 && read<uint16_t>(method + 1) == 0x10;
}

// visit(node, handle, motion): handle 0 for a node that samples nothing.
template <class F>
void motions(uint32_t motion_start, uint32_t model, F &&visit) {
    unsigned count = 0;
    for (unsigned layer = 0; layer < 7; layer++)
        for (auto node = rd(model + 0x28 + layer * 20); node; node = rd(node + 4)) {
            const auto method = rd(rd(node) + 0x38);
            const bool sampled = method == motion_start;
            if (!sampled && !empty_sample(method)) {
                // Name the layer and node class so the motion can be looked up in the game's code.
                char why[160];
                std::snprintf(why, sizeof why, "Independent animation: unverified motion node/layer (layer %u, class %08X, start %08X)",
                              layer, rd(node), rd(rd(node) + 0x38));
                throw std::runtime_error(why);
            }
            if (count++ == 128)
                throw std::runtime_error("Motion queue exceeds verified bound");
            auto handle = sampled ? rd(node + 0x34) : 0, next = rd(node + 4);
            visit(node, handle, Motion{0, layer, 0, sampled ? read<float>(node + 0x24) : 0.f,
                              read<float>(node + 0x10), read<float>(node + 0x1c),
                              next ? read<float>(next + 0x10) : 0.f});
        }
}

} // namespace animation_input
} // namespace xi12::scene
