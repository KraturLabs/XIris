// FFXI's painted colours, light settings and fog use the game's 2.2 response.
// Modern uses linear RGB internally. Apply coverage and visibility in that space.
// Keep alpha, depth, normals, material parameters and sampling probabilities unchanged.
float3 linear_rgb(float3 authored) { return pow(max(authored, 0), 2.2); }
float3 scene_rgb(float3 authored, bool modern) { return modern ? linear_rgb(authored) : authored; }
float3 game_rgb(float3 light) { return pow(max(light, 0), 1 / 2.2); }

// An additive source stores both an authored tint and light power. Decode its
// chromaticity without applying the transfer curve to the power of every spark.
float3 emission_rgb(float3 source) {
    const float power = max(source.r, max(source.g, source.b));
    return linear_rgb(source / max(power, 1e-8)) * max(power, 0);
}

// Classic SDR reconstructs bounded samples. Fit the complete lit sample to the
// game's brightness, preserving the hue of highlights by moving towards white.
// This is the end of lighting for a sample. Never use this result to infer a light.
float3 classic_sample(float3 rgb) {
    rgb = max(rgb, 0);
    const float peak = max(rgb.r, max(rgb.g, rgb.b));
    if (peak <= 1) return rgb;
    const float3 weights = float3(.2126, .7152, .0722);
    const float3 gap = peak - rgb;
    const float left = dot(max(1 - rgb, 0), weights);
    return 1 - gap * (left / max(dot(gap, weights), 1e-8));
}

// Each source contributes its own blocked light. Filtering a single shadow
// fraction for all colours lets a blocked red lamp darken an unblocked blue one.
float3 blocked_fraction(float3 blocked, float3 all_light) {
    // A reciprocal can round down when all of a light is blocked. Keep black exact.
    const float3 divisor = max(all_light, 1e-8);
    return saturate(max(step(divisor, blocked), blocked / divisor));
}
float3 arriving(float3 light, float3 blocked) { return light * (1 - blocked); }

// The legacy input already includes its direct term. Enhanced lighting starts in shade.
float3 under_sun(float3 surface, float3 direct, float power, float shadow, bool shaded) {
    const float3 ambient = shaded ? surface : surface - direct;
    return ambient + arriving(direct * power, shadow);
}

// A stack of alpha blends, additive lights and signed subtractions is affine.
// Keep the foreground and change only the transmitted background.
float3 replace_surface(float3 composite, float3 original, float3 lit, float transmission) {
    return composite + (lit - original) * transmission;
}
