#pragma once
// The points of this frame's lamps where the game has their light (look_lamps_frame): every draw leaves those lamps out
// of the game's own lighting (our light takes them), and asks this for each point light it carries, so a draw's question
// must cost the same with 32 lamps or 512. A table sorted by 1-unit cells of the world; each point is listed in every cell
// within 0.05 units of it (the match's reach: 2.5e-3 squared), so a question looks in its own cell alone.
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace xi12::native {
class LampPoints {
public:
    void clear() { cells_.clear(); first_ = {}; any_ = false; }
    void add(const DirectX::XMFLOAT3 &p) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::fabs(p.x) > 5e5f || std::fabs(p.y) > 5e5f ||
            std::fabs(p.z) > 5e5f)
            return;
        if (!any_) { first_ = p; any_ = true; }
        constexpr float kNear = 0.05f;
        const int x0 = int(std::floor(p.x - kNear)), x1 = int(std::floor(p.x + kNear));
        const int y0 = int(std::floor(p.y - kNear)), y1 = int(std::floor(p.y + kNear));
        const int z0 = int(std::floor(p.z - kNear)), z1 = int(std::floor(p.z + kNear));
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y)
                for (int z = z0; z <= z1; ++z)
                    cells_.push_back({key(x, y, z), p});
    }
    void finish() { std::sort(cells_.begin(), cells_.end(), [](const Cell &a, const Cell &b) { return a.key < b.key; }); }
    bool contains(float x, float y, float z) const {
        if (cells_.empty() || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || std::fabs(x) > 5e5f ||
            std::fabs(y) > 5e5f || std::fabs(z) > 5e5f)
            return false;
        const uint64_t k = key(int(std::floor(x)), int(std::floor(y)), int(std::floor(z)));
        auto i = std::lower_bound(cells_.begin(), cells_.end(), k, [](const Cell &c, uint64_t v) { return c.key < v; });
        for (; i != cells_.end() && i->key == k; ++i) {
            const float dx = x - i->at.x, dy = y - i->at.y, dz = z - i->at.z;
            if (dx * dx + dy * dy + dz * dz < 2.5e-3f)
                return true;
        }
        return false;
    }
    bool empty() const { return !any_; }
    const DirectX::XMFLOAT3 &first() const { return first_; }   // (the first point added: the nearest lamp)
private:
    struct Cell { uint64_t key; DirectX::XMFLOAT3 at; };
    static uint64_t key(int x, int y, int z) {
        const auto part = [](int v) { return uint64_t(uint32_t(v + (1 << 20)) & 0x1FFFFFu); };
        return part(x) << 42 | part(y) << 21 | part(z);
    }
    std::vector<Cell> cells_;
    DirectX::XMFLOAT3 first_{};
    bool any_ = false;
};
}
