// Spells' heat-haze steps drawn in runs (distort_replay.inl): the game's copy of the world into its picture, and the fan
// that reads that picture back over the world. Compiled with fxc at build time (src/d3d8/CMakeLists.txt): no compile on
// a spell's first cast.
cbuffer Step : register(b0) {
    float4 alpha;      // x: the copy's texture factor alpha, y: the fan's, z: floating picture, w: linear light
    float4 size;       // the picture's real size (xy)
    float4 copy_fog;   // the copy's fog colour (rgb), its factor (a; 1 none)
    float4 fan_fog;    // the fan's fog colour (rgb); w: its sampler (address u * 3 + v)
    float4 test;       // the fan's alpha test (x: D3DCMP, 0 none), its reference (y)
};
Texture2D<float4> world : register(t0);
Texture2D<float4> picture : register(t1);
SamplerState mirror : register(s0);   // as the game's copy: bilinear, mirrored
SamplerState at0 : register(s1); SamplerState at1 : register(s2); SamplerState at2 : register(s3);   // the fan's way, by
SamplerState at3 : register(s4); SamplerState at4 : register(s5); SamplerState at5 : register(s6);   // address u * 3 + v
SamplerState at6 : register(s7); SamplerState at7 : register(s8); SamplerState at8 : register(s9);   // (0 wrap, 1 mirror, 2 clamp)
struct In { float4 pos : POS; float2 uv : UV; float4 colour : COL; float fog : FOG; };
struct Out { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 colour : COLOR0; float fog : TEXCOORD1; };
Out vs_fan(In v) { Out o; o.pos = v.pos; o.uv = v.uv; o.colour = v.colour; o.fog = v.fog; return o; }
Out vs_copy(In v) { Out o; o.pos = float4(v.pos.xy / size.xy * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = v.uv; o.colour = 0; o.fog = 1; return o; }
float4 ps_copy(Out i) : SV_Target {
    const float3 scene = world.SampleLevel(mirror, i.uv, 0).rgb;
    const float3 fog = alpha.w ? pow(max(copy_fog.rgb, 0), 2.2) : copy_fog.rgb;
    return float4(lerp(fog, alpha.z ? scene : saturate(scene), copy_fog.a), saturate(alpha.x));
}
// The fan: the picture the copy just drew, read by the card, as the fixed-function stage the game set (MODULATE2X colour,
// MODULATE4X alpha), its fog, its alpha test (pipeline.cpp's emit_alpha_test).
float4 ps_fan(Out i) : SV_Target {
    float3 tex;
    switch (uint(fan_fog.w)) {
    case 0: tex = picture.Sample(at0, i.uv).rgb; break; case 1: tex = picture.Sample(at1, i.uv).rgb; break;
    case 2: tex = picture.Sample(at2, i.uv).rgb; break; case 3: tex = picture.Sample(at3, i.uv).rgb; break;
    case 5: tex = picture.Sample(at5, i.uv).rgb; break; case 6: tex = picture.Sample(at6, i.uv).rgb; break;
    case 7: tex = picture.Sample(at7, i.uv).rgb; break; case 8: tex = picture.Sample(at8, i.uv).rgb; break;
    default: tex = picture.Sample(at4, i.uv).rgb; break;
    }
    // A copy already carries scene light. Decode the authored tint and fog only.
    float3 tint = i.colour.rgb * 2, fog = fan_fog.rgb;
    if (alpha.w) { tint = pow(max(tint, 0), 2.2); fog = pow(max(fog, 0), 2.2); }
    const float3 light = tex * tint;
    float4 c = float4(lerp(fog, alpha.z ? light : saturate(light), saturate(i.fog)), saturate(i.colour.a * alpha.y * 4));
    const int t = int(test.x);
    if (t) {
        const float a = floor(saturate(c.a) * 255 + 0.5), r = test.y;
        if (!(t == 2 ? a < r : t == 3 ? a == r : t == 4 ? a <= r : t == 5 ? a > r : t == 6 ? a != r : t == 7 ? a >= r : t == 8)) discard;
    }
    return c;
}
