// Ported from Vana Client's cloth.rs (MIT, Copyright (c) 2026 Lenon Kitchens);
// see cloth.hpp for the notice and the local-client verification.
#include "cloth.hpp"
#include <cmath>

namespace xi12::scene {
namespace {
struct V {
    float x, y, z;
};
V load(const float *p) { return {p[0], p[1], p[2]}; }
void store(float *p, V v) { p[0] = v.x; p[1] = v.y; p[2] = v.z; }
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(V a) { return std::sqrt(dot(a, a)); }
// A zero vector stays zero.
V norm(V v) {
    const float l = length(v);
    return l > 0 ? v * (1 / l) : V{0, 0, 0};
}
V transform(const float *m, V v) {
    return {v.x * m[0] + v.y * m[4] + v.z * m[8] + m[12], v.x * m[1] + v.y * m[5] + v.z * m[9] + m[13],
            v.x * m[2] + v.y * m[6] + v.z * m[10] + m[14]};
}
// The file stores positions pre-multiplied by their weights.
V skin(const ClothSpec &s, const ClothFrame &f, uint32_t i) {
    const float *a = f.matrices + size_t(s.bones[i * 2]) * 16;
    if (i < s.one) return transform(a, load(&s.source[size_t(i) * 3]));
    const float *p = &s.source[size_t(s.one) * 3 + size_t(i - s.one) * 8];
    const float *b = f.matrices + size_t(s.bones[i * 2 + 1]) * 16;
    V out;
    out.x = p[0] * a[0] + a[4] * p[2] + a[8] * p[4] + a[12] * p[6] + p[1] * b[0] + b[12] * p[7] + b[4] * p[3] + b[8] * p[5];
    out.y = a[1] * p[0] + a[5] * p[2] + a[9] * p[4] + a[13] * p[6] + b[13] * p[7] + b[1] * p[1] + b[5] * p[3] + b[9] * p[5];
    out.z = a[2] * p[0] + a[6] * p[2] + a[10] * p[4] + a[14] * p[6] + b[14] * p[7] + b[2] * p[1] + b[6] * p[3] + b[10] * p[5];
    return out;
}
void integrate(const ClothSpec &s, const ClothFrame &f, std::vector<ClothParticle> &p) {
    const V wind_dir = load(f.wind_dir);
    for (uint32_t i = 0; i < p.size(); ++i) {
        if (s.pinned(i)) continue;
        auto &q = p[i];
        const V cur = load(q.cur);
        const V velocity = (cur - load(q.prev)) * s.damping;
        store(q.prev, cur);
        V next = cur + velocity;
        next.y += s.gravity * 0.1f;
        if (f.wind) {
            // Last step's normal plus the wind, not normalised; against the wind, the difference.
            V w = load(q.normal) + wind_dir;
            if (dot(w, w) < 0.01f) w = wind_dir - load(q.normal);
            next = next + w * (f.wind_strength * 0.1f);
        }
        store(q.cur, next);
    }
    for (unsigned pass = 0; pass < 4; ++pass)
        for (size_t n = 0; n < s.edges.size(); ++n) {
            const auto &e = s.edges[n];
            const float k = s.k[n >= s.group1];
            auto &a = p[e.a & 0x7fff], &b = p[e.b & 0x7fff];
            V d = load(b.cur) - load(a.cur);
            const float len = length(d);
            if (len > 1e-4f) {
                d = d * ((e.rest - len) * k / len);
                if (!(e.a & 0x8000)) store(a.cur, load(a.cur) - d);
                if (!(e.b & 0x8000)) store(b.cur, load(b.cur) + d);
            }
        }
}
// Segment A-B against sphere (c, r). 0: both inside; 4: apart; 1/2/3: push B / A / both.
unsigned segment_sphere(float r, V c, V a, V b, V &push) {
    const float r2 = r * r;
    const V da = a - c, db = b - c, u = norm(b - a);
    const unsigned bits = unsigned(r2 < dot(da, da)) | unsigned(r2 < dot(db, db)) << 1;
    const auto out = [&](V v) { return norm(v) * (r - length(v)); };
    push = {0, 0, 0};
    if (bits == 1) {
        const V nu = u * -1.f;
        const V q = nu * dot(c - b, nu) + b;
        if (1e-4f <= dot(norm(q - b), nu)) {
            const V l = q - c;
            if (r2 < dot(l, l)) return 4;
            push = out(l);
        } else push = out(db);
        return 1;
    }
    if (bits == 2) {
        const V q = u * dot(c - a, u) + a;
        if (dot(norm(q - a), u) < 1e-4f) { push = out(da); return 2; }
        const V l = q - c;
        if (r2 < dot(l, l)) return 4;
        push = out(l);
        return 2;
    }
    if (bits == 3) {
        const V q = u * dot(c - a, u) + a;
        if (dot(norm(q - a), u) < 1e-4f || 0 < dot(norm(q - b), u)) return 4;
        const V l = q - c;
        if (r2 < dot(l, l)) return 4;
        push = out(l);
        return 3;
    }
    return 0;
}
// Edge a-b against a sphere swept from `c` to `to` in steps of r.
void sweep(std::vector<ClothParticle> &p, uint16_t a, uint16_t b, V &c, V to, float r) {
    auto &pa = p[a & 0x7fff], &pb = p[b & 0x7fff];
    const bool a_free = !(a & 0x8000), b_free = !(b & 0x8000);
    const V a_prev = load(pa.prev), a_cur = load(pa.cur), b_cur = load(pb.cur);
    const V b_prev = b_free ? load(pb.prev) : b_cur;
    // The two bounding spheres must meet.
    const V l1 = a_cur - b_prev, l2 = b_cur - a_prev;
    const float f1 = dot(l1, l1), f2 = dot(l2, l2);
    const V mid_e = f2 < f1 ? b_prev + l1 * 0.5f : a_prev + l2 * 0.5f;
    const float r_e = (f2 < f1 ? f1 : f2) * 0.5f;
    const V d = to - c;
    const float fd = dot(d, d);
    const V mid_s = c + d * 0.5f;
    const float r_s = fd < 1e-6f ? r * r : r * r + fd;
    const V gap = mid_e - mid_s;
    if (dot(gap, gap) > r_s + r_e) return;
    float dist = length(d);
    const V dir = norm(d);
    for (;;) {
        V push;
        const unsigned k = segment_sphere(r, c, load(pa.cur), load(pb.cur), push);
        if (k == 0 || k == 4) return;
        if ((k == 1 || k == 3) && b_free) store(pb.cur, load(pb.cur) + push);
        if ((k == 2 || k == 3) && a_free) store(pa.cur, load(pa.cur) + push);
        dist -= r;
        if (dist >= 1e-6f) c = c + dir * r;
        else c = to;
        if (!(dist > 0)) return;
    }
}
void collide(const ClothSpec &s, const ClothFrame &f, ClothState &state) {
    auto &p = state.particles;
    const size_t count = s.spheres.size();
    if (!count) return;
    // An unused table slot (0xCD fill) makes the original read memory before
    // the palette; skip it, and any index past the table.
    std::vector<V> centre(count);
    std::vector<float> radius(count);
    std::vector<uint8_t> used(count);
    for (size_t i = 0; i < count; ++i) {
        const auto slot = s.spheres[i];
        if (slot >= f.sphere_count) continue;
        const auto &sphere = f.spheres[slot];
        if (sphere.bone < 0 || uint32_t(sphere.bone) >= f.bones || !(sphere.radius > 0) || !std::isfinite(sphere.radius)) continue;
        centre[i] = transform(f.matrices + size_t(sphere.bone) * 16, load(sphere.offset));
        radius[i] = sphere.radius;
        used[i] = 1;
    }
    // Each edge takes the last listed sphere its first particle is near.
    std::vector<int> owner(s.edges.size(), -1);
    for (size_t n = 0; n < s.edges.size(); ++n) {
        const V a = load(p[s.edges[n].a & 0x7fff].cur);
        for (size_t i = 0; i < count; ++i) {
            if (!used[i]) continue;
            const V gap = a - centre[i];
            if (dot(gap, gap) <= radius[i] * radius[i] * 1.5f) owner[n] = int(int8_t(uint8_t(s.spheres[i])));
        }
    }
    for (size_t i = 0; i < count; ++i) {
        if (!used[i]) continue;
        // The original's first sweep starts from uninitialised memory; ours from the current centre.
        V c = state.sphere_prev_valid[i] ? load(state.sphere_prev[i].data()) : centre[i];
        for (size_t n = 0; n < s.edges.size(); ++n) {
            const auto &e = s.edges[n];
            if (owner[n] != int(s.spheres[i]) || (e.a & 0x8000)) continue;
            sweep(p, e.a, e.b, c, centre[i], radius[i]);
            if (!(e.b & 0x8000)) sweep(p, e.b, e.a, c, centre[i], radius[i]);
        }
        store(state.sphere_prev[i].data(), centre[i]);
        state.sphere_prev_valid[i] = 1;
    }
}
void normals(const ClothSpec &s, std::vector<ClothParticle> &p) {
    for (auto &q : p) { q.normal[0] = 0; q.normal[1] = 1; q.normal[2] = 0; }
    for (const auto &t : s.triangles) {
        const V v0 = load(p[t[0]].cur);
        const V n = cross(load(p[t[2]].cur) - v0, load(p[t[1]].cur) - v0);
        for (auto i : t) store(p[i].normal, load(p[i].normal) + n);
    }
    for (auto &q : p) store(q.normal, norm(load(q.normal)));
}
} // namespace

void cloth_step(const ClothSpec &s, ClothState &state, const ClothFrame &f) {
    const uint32_t count = s.particles();
    if (!count || !f.matrices || s.required_bones > f.bones) return;
    if (state.particles.size() != count) { state.particles.assign(count, {}); state.reset = true; }
    if (state.sphere_prev.size() != s.spheres.size()) {
        state.sphere_prev.assign(s.spheres.size(), {});
        state.sphere_prev_valid.assign(s.spheres.size(), 0);
    }
    auto &p = state.particles;
    if (state.reset) {
        for (uint32_t i = 0; i < count; ++i) {
            const V at = skin(s, f, i);
            store(p[i].cur, at);
            store(p[i].prev, at);
        }
    } else {
        const V moved = load(f.moved);
        const V d_cur = moved * (0.75f - s.inertia), d_prev = moved * 0.75f;
        for (uint32_t i = 0; i < count; ++i) {
            if (s.pinned(i)) store(p[i].cur, skin(s, f, i));
            else {
                store(p[i].cur, load(p[i].cur) + d_cur);
                store(p[i].prev, load(p[i].prev) + d_prev);
            }
        }
        integrate(s, f, p);
        collide(s, f, state);
    }
    normals(s, p);
    state.reset = false;
}
} // namespace xi12::scene
