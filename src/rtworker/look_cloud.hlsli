// Living Atmosphere. All callers project world points along the sun onto the same drifting
// pattern. Only the direct sunlight is taken out, never the open sky or lamps.
float cloud_hash(float2 p) {
    float3 v = frac(p.xyx * float3(.1031, .1030, .0973));
    v += dot(v, v.yzx + 33.33);
    return frac((v.x + v.y) * v.z);
}
float cloud_noise(float2 p) {
    float2 i = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(cloud_hash(i), cloud_hash(i + float2(1, 0)), f.x),
                lerp(cloud_hash(i + float2(0, 1)), cloud_hash(i + 1), f.x), f.y);
}
float cloud_shade(float3 p, float4 cloud) {
    [branch] if (cloud.w <= 0) return 0;
    float2 q = (p.xz + p.y * cloud.xy + float2(1, .44) * cloud.z) / 89;
    float n = .63 * cloud_noise(q) + .265 * cloud_noise(q * 2.32 + 11) + .105 * cloud_noise(q * 5.62);
    return cloud.w * smoothstep(.54, .768, n);
}

// Colour of the fog along a world ray from the eye. Leave visibility and hue recovery alone.
float3 sky_air(float3 air, float3 ray, float keep, float4 source) {
    [branch] if (source.w <= 0 || keep >= 1) return air;
    float elevation = -source.y;
    float low = (1 - smoothstep(.02, .56, elevation)) * smoothstep(-.23, .015, elevation);
    float align = dot(ray, source.xyz);
    float toward = pow(saturate(.5 + .5 * align), 4);
    float away = saturate(.2 - .8 * align);
    float3 warm = lerp(float3(.095, .081, .055), float3(.33, .137, .035), low);
    float3 cool = float3(-.078, -.021, .095);
    float horizon = 1 - smoothstep(.15, .75, abs(ray.y));
    float w = source.w * horizon * smoothstep(-.24, .14, elevation) * smoothstep(0, .33, 1 - keep);
    return saturate(air + w * (toward * warm * (1 - air * .65) + away * cool * (.2 + .8 * low) * (.6 + air * .4)));
}
