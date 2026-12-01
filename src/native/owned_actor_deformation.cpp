#include "owned_actor_deformation.hpp"
#include "cpu_deform.hpp"
#include <cmath>
#include <cstring>

namespace xi12::native {
std::shared_ptr<OwnedActorDeformation> deform_owned_actor(const OwnedActorAssets &assets,
                                                          const scene::PoseData &pose,
                                                          const std::vector<scene::ClothState> *cloth,
                                                          bool gpu_skin) {
    auto result = std::make_shared<OwnedActorDeformation>();
    result->parts.resize(assets.parts.size());
    size_t cloth_index = 0;
    for (size_t i = 0; i < assets.parts.size(); ++i) {
        const auto &part = assets.parts[i];
        if (part.cloth) {
            const auto *state = cloth && cloth_index < cloth->size() ? &(*cloth)[cloth_index] : nullptr;
            ++cloth_index;
            if (!state) continue; // pose-only comparison: bones do not place cloth
            if (state->reset || state->particles.size() != part.cloth->particles()) return {};
            auto &positions = result->parts[i].positions[0];
            auto &normals = result->parts[i].normals[0];
            positions.resize(size_t(part.vertices) * 3); normals.resize(size_t(part.vertices) * 3);
            for (size_t v = 0; v < part.vertices; ++v) {
                const auto &particle = state->particles[part.cloth_particle[v]];
                memcpy(&positions[v * 3], particle.cur, 12); memcpy(&normals[v * 3], particle.normal, 12);
            }
            continue;
        }
        if (!part.mirrors || part.mirrors > 2 || part.vertices < part.one + part.two ||
            part.required_bones > pose.matrices.size() / 16 ||
            part.work.size() != size_t(part.vertices) * part.mirrors)
            return {};
        const auto source_size = size_t(part.one) * 6 + size_t(part.two) * 14;
        for (unsigned mirror = 0; mirror < part.mirrors; ++mirror) {
            if (part.source.streams[mirror].size() != source_size) return {};
            if (gpu_skin) continue; // GPU mode never executes the replaced noncloth CPU skin/write path.
            auto &positions = result->parts[i].positions[mirror];
            auto &normals = result->parts[i].normals[mirror];
            positions.resize(size_t(part.vertices) * 3); normals.resize(size_t(part.vertices) * 3);
            write_cpu_skin(positions.data(), normals.data(), part.source.streams[mirror].data(),
                pose.matrices.data(), part.work.data() + mirror * part.vertices,
                part.one, part.two, part.vertices, mirror != 0);
        }
    }
    return result;
}
#ifdef XI12_SCENE_DEBUG
OwnedActorDisplacement measure_owned_actor_displacement(const OwnedActorAssets &assets,
    const scene::PoseData &a, const scene::PoseData &b) {
    const auto from = deform_owned_actor(assets, a), to = deform_owned_actor(assets, b);
    if (!from || !to) return {};
    OwnedActorDisplacement result;
    double square = 0;
    for (size_t p = 0; p < from->parts.size(); ++p) {
        for (unsigned m = 0; m < assets.parts[p].mirrors; ++m) {
            const auto &x = from->parts[p].positions[m], &y = to->parts[p].positions[m];
            for (size_t v = 0; v < x.size(); v += 3) {
                double distance2 = 0;
                for (size_t c = 0; c < 3; ++c) {
                    const double d = double(x[v+c]) - y[v+c]; distance2 += d*d;
                }
                if (!std::isfinite(distance2)) return {};
                const double distance = std::sqrt(distance2);
                ++result.vertices; result.over_one_cm += distance > .01;
                result.max = (std::max)(result.max, distance); square += distance2;
            }
        }
    }
    if (result.vertices) result.rms = std::sqrt(square / result.vertices);
    return result;
}
#endif
}
