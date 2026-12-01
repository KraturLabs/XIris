#pragma once
#include <cstdint>

namespace xi12::native {
// Entity flags describe requests; the actor bit is the native reader's
// committed display state and can change a tick later.
struct SceneActorVisibility {
    bool invisible, base_hidden, event_hidden, selection_hidden;
    bool native_hide_known, native_hidden, hidden;
};

inline SceneActorVisibility scene_actor_visibility(uint32_t flags, bool invisible,
                                                  bool native_hide_known, bool native_hidden) {
    const bool base = (flags & ((1u << 14) | (1u << 15))) != 0;
    const bool event = (flags & (1u << 17)) != 0;
    const bool selection = (flags & (1u << 23)) != 0;
    return {invisible, base, event, selection, native_hide_known, native_hidden,
            invisible || selection || (native_hide_known ? native_hidden : base)};
}
}
