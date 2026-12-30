#pragma once
#include "protocol.hpp"
#include <vector>

namespace xi12::scene {
// Read-only authored material/texture discovery for the verified V2 format.
// No original draw, state setter, texture lookup function or GPU readback runs.
uint32_t authored_hidden_groups(uint32_t raw);
uint32_t recipe_group(uint32_t authored_flags, uint32_t reflection_flags, bool reflective_part);
using RecipeTexture = uint64_t (*)(void *, uint32_t native, uint32_t record);
std::vector<RecipeDraw> resolve_recipes(uint32_t raw, uint32_t texture_manager, uint64_t mesh,
                                      RecipeTexture texture, void *context, uint32_t hidden_groups,
                                      bool include_suppressed, uint32_t default_factor, float &light_gain,
                                      bool cloth = false, const char **cause = nullptr, uint32_t *detail = nullptr,
                                      uint64_t *carried_texture = nullptr); // in: bound before this part; out: after
} // namespace xi12::scene
