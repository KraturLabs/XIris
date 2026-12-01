#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace xi12::native {
struct OwnedActorVertices {
    std::array<std::vector<float>, 2> streams;

    void capture(unsigned mirror, const float *source, size_t count) {
        streams[mirror].assign(source, source + count);
    }
};
}
