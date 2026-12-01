#pragma once
// Cloth meshes (capes, banners): the original client's particle simulation.
//
// The algorithm and its constants follow Vana Client's reverse engineering of
// FFXiMain (crates/vana-client/src/client/cloth.rs and its MODLOG section
// "Cloth: wind gusts and the cloth simulation"), checked here against the
// local client image (solver 0x10023710, collision 0x10023be0, sweep
// 0x10024030, normals 0x10024910).
//
// Portions ported from Vana Client, MIT License,
// Copyright (c) 2026 Lenon Kitchens. Permission is hereby granted, free of
// charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without
// restriction, including without limitation the rights to use, copy, modify,
// merge, publish, distribute, sublicense, and/or sell copies of the Software,
// and to permit persons to whom the Software is furnished to do so, subject to
// the following conditions: The above copyright notice and this permission
// notice shall be included in all copies or substantial portions of the
// Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.
#include <array>
#include <cstdint>
#include <vector>

namespace xi12::scene {
struct ClothEdge {
    uint16_t a, b; // particle index; bit 15 = that end never moves
    float rest;
};
// Skeleton collision sphere (64 slots after the skeleton's point table).
struct ClothSphere {
    int32_t bone = -1;
    float radius = 0;
    float offset[3]{};
};
// Authored data of one cloth mesh, copied out of the game's resource.
struct ClothSpec {
    uint32_t one = 0, two = 0;           // one-bone then two-bone particles, file order
    uint32_t pins_one = 0, pins_two = 0; // the first of each block follow the skin
    uint32_t group1 = 0;                 // edges [0, group1) use k[0], the rest k[1]
    std::vector<ClothEdge> edges;
    float k[2]{}, damping = 0, gravity = 0, inertia = 0;
    std::vector<uint16_t> spheres;                  // listed skeleton sphere slots
    std::vector<std::array<uint16_t, 3>> triangles; // normal += cross(p2 - p0, p1 - p0)
    std::vector<float> source;                      // one * 3 floats, then two * 8 (x1,x2,y1,y2,z1,z2,w1,w2)
    std::vector<uint32_t> bones;                    // two palette indices a particle
    uint32_t required_bones = 0;
    uint32_t particles() const { return one + two; }
    bool pinned(uint32_t i) const { return i < one ? i < pins_one : i - one < pins_two; }
};
struct ClothParticle {
    float cur[3], prev[3], normal[3];
};
// One mesh instance. Positions are world space, as in the original.
struct ClothState {
    std::vector<ClothParticle> particles;
    std::vector<std::array<float, 3>> sphere_prev; // last step's sphere centres
    std::vector<uint8_t> sphere_prev_valid;
    bool reset = true; // the next step snaps every particle to the skin
};
struct ClothFrame {
    const float *matrices = nullptr; // world bone palette, 16 floats a bone
    uint32_t bones = 0;
    const ClothSphere *spheres = nullptr; // skeleton table
    uint32_t sphere_count = 0;
    float moved[3]{};      // the actor's world move this update
    bool wind = false;     // false on covered floors
    float wind_dir[3]{};   // zone wind direction
    float wind_strength = 0;
};
// One original update: pins to the skin, free particles integrate, four
// constraint passes, sphere collision, normals.
void cloth_step(const ClothSpec &spec, ClothState &state, const ClothFrame &frame);
} // namespace xi12::scene
