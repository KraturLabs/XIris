// What more than one of the helper's programs computes, written once so the copies cannot drift apart. Included after
// the program's own declarations. The part under LOOK_VIEW reads the view's constants (inverse_view, projection,
// depth_map, size, jitter): the sun pass (look_sun.hlsl) and path tracing (look_bounce.hlsl) have them and define it;
// grain removal (look_clean.hlsl) and the shadow maps (look_maps.hlsl) take the part above it. The lamps' shared
// functions are in look_lamps.hlsli.
#ifndef LOOK_COMMON_HLSLI
#define LOOK_COMMON_HLSLI
// A 32-bit integer hash: the sun pass's and the shadow maps' dither, path tracing's random numbers.
uint hash(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}
// Our raster's true face normal (view space), from its octahedral 16 + 16 bits (x low, y high; pipeline.hpp's oct16).
float3 unoct(uint q) {
    const float2 e = float2(asint(uint2(q << 16, q)) >> 16) / 32767;
    float3 n = float3(e, 1 - abs(e.x) - abs(e.y));
    const float t = saturate(-n.z);
    n.xy += float2(n.x >= 0 ? -t : t, n.y >= 0 ? -t : t);
    return normalize(n);
}
// A cut-out's stored card distance (scenery_renderer.cpp's ps_sun_cut) is the surface shown when it is the depth's own
// within a fiftieth. A character writes none: what is stored under it is the scenery behind, farther off. Within a
// thousandth, whole trees and patches of grass came out up to a hundredth off in some frames while walking, were taken
// for characters, and flashed to the picture without path tracing.
bool card_shown(float exact, float w) { return abs(exact - w) <= 0.02 * w; }
// The game's picture starts in shade: the stored sun share is not in its colour (src/native/look_helper.inl's shade_first_).
bool in_shade(float4 term) { return term.a > 0; }
// ... and how much of what the renderer lit there still shows under the game's effects: known under path tracing in such a
// picture (`shade`), and none under one that covers it whole; else 1: what they cover is told from the two pictures alone.
float shows(float4 term, bool shade) { return shade ? term.a : 1; }
// The game's effects at pixel `px` laid over light `light` that is not the game's (path tracing's, grain removal's), from
// the game's picture `colour` and the same before its effects `before`: what they added, as light (exact for an effect
// that adds light, a spell's glow), and what they darkened, by the share they darkened it (exact for one that darkens,
// smoke). Taken as one difference, a spell's dark smoke over shade took more than the traced light held there (the
// picture before effects has no shadow under path tracing) and went black. `left`: how much of the light under them they
// let through (shows), where the renderer said: exact then for those that blend as well.
float3 effects(float3 light, Texture2D<float4> colour, Texture2D<float4> before, uint2 px, float left) {
    const float3 v = colour[px].rgb, b = before[px].rgb * left;
    light *= left;
    return light * lerp(1, min(v, b) / max(b, 1e-4), step(1.0 / 255, b)) + max(v - b, 0);   // (untouched: the same to the bit)
}
// ... and over water, whose mirror lies on what they draw (the sea's sheet), not under it: `light` holds the mirror's light
// (rgb) by its share (a). The share comes off the water as the effects leave it, off what they add to a dark bed as off
// what they take from a bright one: off the bed alone, the same sheet was greener over the dark bed than over the bright
// one beside it, a straight line across Valkurm's sea at dusk. (The share is a half at most: water_share.)
float3 effects_under(float3 light, float4 mirror, Texture2D<float4> colour, Texture2D<float4> before, uint2 px, float left) {
    const float3 seen = mirror.a * mirror.rgb;
    return effects(max(light - seen, 0) / (1 - mirror.a), colour, before, px, left) * (1 - mirror.a) + seen;
}
#ifdef LOOK_VIEW
// The picture's rays meet a swaying plant as it stands this frame (look_scene.cpp: its instance with mask 1; its
// first pose, kept for the light meters, has mask 2; a still shape has both).
#define PICTURE_RAYS 1
float view_w(float d) { return depth_map.x / (d - depth_map.y); }
// The world point pixel `px` shows at view distance `w` (the unshifted point (i, j) - jitter).
float3 point_at(int2 px, float w) {
    const float2 at = float2(px) - jitter.xy;
    const float2 ndc = float2(2 * at.x * size.z - 1, 1 - 2 * at.y * size.w);
    const float z = depth_map.z * w;
    const float3 p = float3((ndc.x * w - z * projection.z) / projection.x, (ndc.y * w - z * projection.w) / projection.y, z);
    return mul(float4(p, 1), inverse_view).xyz;
}
#ifndef SHADOW_MAPS
// Rounded rock, seen by a ray toward the sun or moon. Our scenery lights a face turned a little from the light by its
// smooth normal (scenery_renderer.cpp's `cut`), so the same face must not stand in the light's way as a flat one: it
// threw a hard straight-edged shadow over the faces beside it. The cut by true face `n` and smooth normal `sn`:
float round_cut(float3 n, float3 sn, float bend, float3 l, float dial) {
    return lerp(dot(n, l), dot(sn, l), dial * bend);
}
// ... and the share of the light that passes the solid face a ray going `way` meets from its front, at `bary` on triangle
// `primitive_index` of part `part` of the shape whose record starts `b` (rt::Record; vertices: place, normal, at 48 the bend). `to_world`:
// the instance's matrix.
float rounded_past(ByteAddressBuffer b, uint part, uint primitive_index, float2 bary, float4x3 to_world, float3 way, float dial) {
    const uint4 r = b.Load4(part * 32);
    const uint3 v = r.x + b.Load3(r.y + primitive_index * 12) * r.z;
    const float3 p0 = asfloat(b.Load3(v.x)), p1 = asfloat(b.Load3(v.y)), p2 = asfloat(b.Load3(v.z));
    const float3x3 turn = (float3x3)to_world;
    float3 n = cross(mul(p1 - p0, turn), mul(p2 - p0, turn));
    float3 sn = mul(asfloat(b.Load3(v.x + 12)) * (1 - bary.x - bary.y) + asfloat(b.Load3(v.y + 12)) * bary.x +
                    asfloat(b.Load3(v.z + 12)) * bary.y, turn);
    if (!(dot(n, n) > 0) || !(dot(sn, sn) > 0)) return 0;
    n = normalize(n), sn = normalize(sn);
    if (dot(n, way) > 0) n = -n;     // the side the ray came to
    if (dot(sn, n) < 0) return 0;
    const float bend = dot(asfloat(uint3(b.Load(v.x + 48), b.Load(v.y + 48), b.Load(v.z + 48))), float3(1 - bary.x - bary.y, bary.x, bary.y));
    if (bend <= 0) return 0;   // a built model casts as it stands: past a round moulding, slivers of sun lay on shaded barrels (Bastok Markets)
    return smoothstep(0, 0.15, round_cut(n, sn, bend, way, dial));
}
// ... and of that, by how far the ray then went inside the rock to a way out: a bulge, not a hill (the sun came through the
// roof of Meriphataud's tunnel). With no way out (a cave's wall is a shell, nothing behind it) none passes.
float rounded_out(float inside) { return 1 - smoothstep(6, 14, inside); }
static const uint kRoundPasses = 8;   // the faces of its own rock a ray may pass; more: blocked
// The edges of shadows that rock casts. The game's cliffs have few corners, so those shadows have ruler-straight edges.
// Such an edge is as wide as from a light kRockWide times the sun's size, and where rock blocks the light a second ray,
// turned a little by a pattern fixed to the ground, may still get past: it nibbles at the edge, and only at the edge.
static const float kRockWide = 3;
static const float kCragTurn = 0.06, kCragMost = 1.2;   // how far it turns: a share of the way to the rock, and at most these units there
float2 crag_hash(int3 c) {
    uint3 u = uint3(c) * uint3(1597334673u, 3812015801u, 2798796415u);
    uint h = u.x ^ u.y ^ u.z;
    h = (h ^ (h >> 15)) * 2246822519u;
    h ^= h >> 13;
    return float2(h & 65535, h >> 16) / 32767.5 - 1;
}
float2 crag_noise(float3 p) {
    const int3 c = int3(floor(p));
    float3 f = p - floor(p);
    f = f * f * (3 - 2 * f);
    float2 sum = 0;
    for (uint k = 0; k < 8; ++k) {
        const int3 o = int3(k & 1, (k >> 1) & 1, k >> 2);
        const float3 w = lerp(1 - f, f, float3(o));
        sum += crag_hash(c + o) * (w.x * w.y * w.z);
    }
    return sum;
}
// The pattern must bend the edge and never get ahead of it, or a pool of light lies alone inside the shadow (Bibiki Bay's
// seabed): how fast it changes along the ground stays below how fast the ray itself moves. So the fine part is faint, and all
// of it less where the light grazes the ground (`facing`: the face's cosine to the light), where a step along moves the ray little.
float3 crag_way(float3 at, float3 way, float facing, float distance, float footprint) {
    const float2 by = crag_noise(at / 5) + 0.3 * crag_noise(at / 2 + 37) * saturate(2 - 2 * footprint);   // (fine ones not where a pixel is as wide)
    const float3 a = normalize(cross(way, abs(way.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0))), b = cross(way, a);
    return normalize(way + (a * by.x + b * by.y) * (saturate(abs(facing)) * min(kCragTurn, kCragMost / max(distance, 1e-3))));
}
// Whether a triangle of a shape (as rounded_past's) is a cliff's or hill's: a built model's bend is negative, or -0.
bool is_rock(ByteAddressBuffer b, uint part, uint primitive_index) {
    const uint4 r = b.Load4(part * 32);
    return (b.Load(r.x + b.Load(r.y + primitive_index * 12) * r.z + 48) >> 31) == 0;
}
// Land hides the low sun and moon (Slot::sun_real). Our light never comes from lower than 20 degrees, so shadows keep a
// sensible length; what stands behind a ridge was then lit by a sun that had set behind it. A second ray goes toward the REAL
// sun or moon (`real`: its way's x and z; 0: none asked), from kLandLift units above the point: whatever stands lower than
// that over the point casts nothing by it (people, fences, huts and leaves keep the raised light's shadows), and what stands taller
// casts from its own foot out, so the two shadows leave no lit strip between them. Solid scenery alone.
static const float kLandLift = 8;
static const float kLandWide = 3;   // its edge as wide as from a light so many times the sun's size: far land, through the evening's haze
// (Whole floats: in 16 bits each, a low sun's height came in steps, and the shadow's edge jerked along, now and then backwards.)
float3 land_way(float2 real) { return float3(real.x, -sqrt(saturate(1 - dot(real, real))), real.y); }   // (+y is down)
// How much of the answer counts: none from 45 degrees up, all from 35 down.
float land_share(float2 real) { return any(real) ? saturate((0.7071 + land_way(real).y) / 0.1335) : 0; }
bool land_hides(RaytracingAccelerationStructure land, float3 p, float3 way, out float distance) {
    RayDesc ray;
    ray.Origin = p - float3(0, kLandLift, 0);
    ray.Direction = way;
    ray.TMin = 0;
    ray.TMax = 4000;
    RayQuery<RAY_FLAG_CULL_NON_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> q;
    q.TraceRayInline(land, RAY_FLAG_NONE, PICTURE_RAYS, ray);
    q.Proceed();
    distance = q.CommittedRayT();
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}
#endif
#endif
#endif
