#pragma once
#include "body_fade_math.hpp"
#include <cstdio>

namespace xi12::native {
struct SceneObject;
struct SceneRegistry;
struct ActorViewFadeState {
    uintptr_t model=0;
    bool arrival_valid=false,clock_seen=false;
    float arrival=0,last_native_arrival=0;
    uint64_t frame=UINT64_MAX,native_tick=UINT64_MAX,audit_samples=0,audit_mismatches=0;
    float audit_max_error=0,minimum_native_arrival=1;
    uint64_t arrival_samples=0,arrival_mismatches=0;
    BodyNearInput input{},native_input{};
    std::array<float,3> native_eye{};
    float near_value=1,native_expected=1,native_result=1;
    uint8_t alpha=128;
    bool ready=false,audit_valid=false;
};
// Optional VR-only observer/query path. Native simulation executes once and native values are never replaced.
void actor_view_fade_init(SceneRegistry &);
void actor_view_fade_shutdown();
void actor_view_fade_after_update(uintptr_t actor);
void actor_view_fade_end_frame(uint64_t frame);
void actor_view_fade_head(const SceneRegistry &,uint64_t frame,const std::array<float,3> &head);
uint8_t actor_view_fade_alpha(const SceneRegistry &,const SceneObject &);
void actor_view_fade_dump(FILE *,const SceneObject &);
}
