#pragma once
#include "xiris_outline_api.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>

namespace xi12::native {
// Never retain memory or callbacks owned by a plugin. Rendering and plugin
// release can run on different threads. Missing submissions expire at Present.
class ActorOutlineSnapshot {
    std::mutex lock_;
    std::array<XIrisActorOutline, 4096> entries_{};
    size_t count_ = 0;
    unsigned presents_ = 0;
public:
    void submit(const XIrisActorOutline* input, uint32_t count) {
        std::lock_guard lock(lock_);
        count_ = 0;
        presents_ = 0;
        if (!input || count > entries_.size()) return;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& e = input[i];
            if (!e.actor || !e.serverId || !(e.argb >> 24) ||
                !(e.pixels > 0 && e.pixels <= 16) || !std::isfinite(e.pixels) ||
                !e.samples || e.samples > 16) continue;
            entries_[count_++] = e;
        }
        std::sort(entries_.begin(), entries_.begin() + count_,
            [](const auto& a, const auto& b) { return a.actor < b.actor; });
    }
    void present() {
        std::lock_guard lock(lock_);
        if (count_ && ++presents_ >= 2) count_ = 0;
    }
    XIrisActorOutline find(uint32_t actor, uint32_t serverId) {
        std::lock_guard lock(lock_);
        const auto end = entries_.begin() + count_;
        const auto it = std::lower_bound(entries_.begin(), end, actor,
            [](const auto& row, uint32_t key) { return row.actor < key; });
        if (it == end || it->actor != actor || it->serverId != serverId ||
            (it + 1 != end && (it + 1)->actor == actor)) return {};
        return *it;
    }
};
inline ActorOutlineSnapshot& actor_outlines() {
    static ActorOutlineSnapshot snapshot;
    return snapshot;
}
}
