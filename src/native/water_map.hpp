#pragma once
#include "scene_view_query.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The zone's water from above: over each unit square of the world, the level of the water there. Made once a zone from
// the game's own water faces (SceneViewGrid::water), for the scenery's shaders (a texture, scenery_renderer.cpp) and the
// helper's water mirror (as boxes, water_map_boxes). What lies under the level is under water:
// the shoreline is the ground's own, so a square may reach a unit past the water's edge without showing.
namespace xi12::native {
struct WaterMap {
    static constexpr float kNone = 1e30f;   // no water over this square (+y is down: nothing lies below it)
    int width = 0, height = 0;              // squares
    float origin_x = 0, origin_z = 0;       // the world x and z of square (0, 0)'s corner
    std::vector<float> level;               // row by row
    unsigned faces = 0, levels = 0;         // what it was made from: water faces, and how many different levels
    bool empty() const { return level.empty(); }
    float at(float x, float z) const {
        const float cx = std::floor(x - origin_x), cz = std::floor(z - origin_z);
        if (level.empty() || cx < 0 || cz < 0 || cx >= float(width) || cz >= float(height)) return kNone;
        return level[size_t(cz) * width + size_t(cx)];
    }
};

// Each face over the squares it covers and those within a unit of it (corners of the square and of the squares
// round it, tried against the face from above). Two levels over one square: the lower water's, so the higher one's bank
// is not taken for its bed. Nothing where the faces span more than `limit` units either way (not a zone's water).
inline WaterMap water_map_build(const std::vector<SceneViewWater> &faces, int limit = 4096) {
    WaterMap map;
    float low_x = 1e30f, low_z = 1e30f, high_x = -1e30f, high_z = -1e30f;
    for (const auto &f : faces)
        for (const auto *p : {&f.a, &f.b, &f.c}) {
            if (!std::isfinite(p->x) || !std::isfinite(p->z) || !std::isfinite(f.level)) return map;
            low_x = (std::min)(low_x, p->x), high_x = (std::max)(high_x, p->x), low_z = (std::min)(low_z, p->z), high_z = (std::max)(high_z, p->z);
        }
    if (faces.empty()) return map;
    map.origin_x = std::floor(low_x) - 2, map.origin_z = std::floor(low_z) - 2;
    const float wide = std::ceil(high_x) + 3 - map.origin_x, deep = std::ceil(high_z) + 3 - map.origin_z;
    if (!(wide >= 1 && deep >= 1 && wide <= float(limit) && deep <= float(limit))) return map;
    map.width = int(wide), map.height = int(deep);
    map.level.assign(size_t(map.width) * map.height, WaterMap::kNone);
    std::vector<float> seen;
    static constexpr float offsets[5]{-1.f, 0.f, 0.5f, 1.f, 2.f};
    for (const auto &f : faces) {
        const float ax = f.a.x - map.origin_x, az = f.a.z - map.origin_z, bx = f.b.x - map.origin_x, bz = f.b.z - map.origin_z,
                    cx = f.c.x - map.origin_x, cz = f.c.z - map.origin_z;
        const float d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
        if (std::fabs(d) < 1e-9f) continue;   // seen edge on from above
        const auto inside = [&](float x, float z) {
            const float u = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d, v = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d;
            return u >= -0.02f && v >= -0.02f && u + v <= 1.02f;
        };
        const int x0 = (std::max)(0, int(std::floor((std::min)({ax, bx, cx}))) - 2), x1 = (std::min)(map.width - 1, int(std::floor((std::max)({ax, bx, cx}))) + 1);
        const int z0 = (std::max)(0, int(std::floor((std::min)({az, bz, cz}))) - 2), z1 = (std::min)(map.height - 1, int(std::floor((std::max)({az, bz, cz}))) + 1);
        bool used = false;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                bool covers = false;
                for (const float dz : offsets)
                    for (const float dx : offsets) covers = covers || inside(float(x) + dx, float(z) + dz);
                if (!covers) continue;
                float &level = map.level[size_t(z) * map.width + x];
                level = level == WaterMap::kNone ? f.level : (std::max)(level, f.level);
                used = true;
            }
        if (!used) continue;
        ++map.faces;
        if (std::find(seen.begin(), seen.end(), f.level) == seen.end() && seen.size() < 4096) seen.push_back(f.level);
    }
    map.levels = unsigned(seen.size());
    return map;
}

// The water as boxes on the ground, for path tracing's water mirror (look_protocol.hpp's Slot::water_box: a pixel under
// a box's level, seen from above it through the box, takes a mirror ray off that level): the map cut into tiles of
// `tile` units, and in each tile one box a level, drawn close round that level's squares. A box may lie over ground
// that is under the level without being under water; the tiles keep that to the water's own neighbourhood.
struct WaterBox { float level = 0, box[4]{}; };   // min x, min z, max x, max z, in the world
inline std::vector<WaterBox> water_map_boxes(const WaterMap &map, int tile = 96) {
    std::vector<WaterBox> boxes;
    if (map.empty() || tile < 1) return boxes;
    for (int tz = 0; tz < map.height; tz += tile)
        for (int tx = 0; tx < map.width; tx += tile) {
            const size_t first = boxes.size();
            for (int z = tz; z < (std::min)(map.height, tz + tile); ++z)
                for (int x = tx; x < (std::min)(map.width, tx + tile); ++x) {
                    const float level = map.level[size_t(z) * map.width + x];
                    if (level == WaterMap::kNone) continue;
                    size_t i = first;
                    while (i < boxes.size() && boxes[i].level != level) ++i;
                    const float wx = map.origin_x + float(x), wz = map.origin_z + float(z);
                    if (i == boxes.size()) boxes.push_back({level, {wx, wz, wx + 1, wz + 1}});
                    else {
                        float *b = boxes[i].box;
                        b[0] = (std::min)(b[0], wx), b[1] = (std::min)(b[1], wz), b[2] = (std::max)(b[2], wx + 1), b[3] = (std::max)(b[3], wz + 1);
                    }
                }
        }
    return boxes;
}
}
