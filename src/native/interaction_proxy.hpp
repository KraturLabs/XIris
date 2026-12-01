#pragma once
#include <cstdint>
#include <cstring>

namespace xi12::native {
// Exact resident mesh of the traced model-50 counter, not a size threshold.
// The caller also validates the skeletal class, rig and authored draw recipe.
inline bool counter_proxy_vertices(const void *source) {
    constexpr uint32_t expected[]{
        0x00000000,0x360cedba,0x00000000,0x00000000,0x00000000,0xbf800000,
        0x3ac2a0fa,0xbb45436b,0x00000000,0x00000000,0x00000000,0xbf800000,
        0xbac2a0fa,0xbb45436b,0x00000000,0x00000000,0x00000000,0xbf800000
    };
    return source && !std::memcmp(source, expected, sizeof expected);
}
}
