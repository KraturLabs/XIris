#pragma once
#include "native.hpp"
#include "scene_registry.hpp"
#include "scenery_renderer.hpp"
#include <memory>

namespace xi12::native {
// One visual answer. Hidden/Visible are CPU-known native rules; Conditional uses the native GPU count.
// The predicate is a 64-bit count (0..256), so skip zero with EQUAL_ZERO. Never write it into the game actor.
// Body readiness does not imply visibility: a current Hidden answer suppresses that eye's submission.
// Conditional still requires the draw and its GPU predicate; a late CPU zero is not a current hidden rule.
struct CharacterEyeAnswer {
    enum State { Unavailable, Hidden, Visible, Conditional } state = Unavailable;
    ID3D12Resource *predicate = nullptr;
    UINT64 offset = 0;
    uint64_t frame = UINT64_MAX, tested_frame = UINT64_MAX;
    bool late_valid = false;
    uint32_t late_count = 0;
    uint64_t late_frame = UINT64_MAX;
};
class CharacterEyeVisibility {
  public:
    CharacterEyeVisibility(Device &device, Renderer &renderer);
    ~CharacterEyeVisibility();
    bool init();
    void begin(const SceneRegistry &scene);
    void eye(unsigned eye, Image &depth, unsigned width, unsigned height, const DirectX::XMFLOAT4X4 &view,
             const DirectX::XMFLOAT4X4 &projection);
    const std::vector<const SceneObject *> &ordered() const;
    const CharacterEyeAnswer &test(const SceneObject &actor);
    const CharacterEyeAnswer *answer(uintptr_t actor, unsigned eye) const;
    bool glow_position(uintptr_t element, DirectX::XMFLOAT3 &position) const;
    void glow(uintptr_t element, const DirectX::XMFLOAT4X4 &matrix, const DirectX::XMFLOAT4 *corners,
              uintptr_t context, unsigned eye, Image &depth);
    const CharacterEyeAnswer *flare(uintptr_t element, unsigned eye, const float *rect, float z, Image &depth);
    void finish();
    void reference(uintptr_t actor, const float *rect, float depth, uint32_t count);
    void dump(FILE *file) const;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
// Valid after the owned eye scene pass and through this frame's visual consumers.
const CharacterEyeAnswer *character_eye_visibility(Device *, uintptr_t actor, unsigned eye);
// Native world-glow producer. Uses the same answer table, keyed by the effect element rather than a roster actor.
// Conditional still carries its 0..256 GPU count; fraction consumers divide that count by 256 on the GPU.
void character_eye_glow(Device *, uintptr_t element, const DirectX::XMFLOAT4X4 &, const DirectX::XMFLOAT4 *, uintptr_t context);
// Flushes queued UI before changing the condition. Every consumer must end its scope.
void character_eye_condition(Device *, const CharacterEyeAnswer *);
#ifdef XI12_SCENE_DEBUG
void character_eye_reference(Device *, uintptr_t actor, const float *, float, uint32_t);
#endif
} // namespace xi12::native
