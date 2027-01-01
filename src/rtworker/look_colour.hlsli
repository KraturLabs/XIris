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

// Direct light in Classic keeps the brightness the original material could
// show. Use the same gain for every channel. Scenery and bodies do not have
// the same ceiling or the same response to nearly white light.
static const float3 classic_weights = float3(.2126, .7152, .0722);
float classic_budget(float3 direct, float3 shade, float3 ceiling) {
    return dot(min(direct, max(ceiling - shade, 0)), classic_weights);
}
float3 classic_body_sun(float3 direct, float3 shade) {
    return direct * (classic_budget(direct, shade, 1) / max(dot(direct, classic_weights), 1e-8));
}

// Combined lamps in Classic have a single limit before the player's strength
// dials. Scale the visible light by it, never a random sample's importance weight.
float lamp_divisor(float3 total, bool modern) {
    return modern ? 1 : max(1, max(total.r, max(total.g, total.b)) / 1.5);
}

// Fit Classic SDR after noise removal. Keep the hue of a coloured highlight
// as it approaches white. Never infer a light from this display value.
float3 classic_sample(float3 rgb) {
    rgb = max(rgb, 0);
    const float peak = max(rgb.r, max(rgb.g, rgb.b));
    if (peak <= 1) return rgb;
    const float3 gap = peak - rgb;
    const float left = dot(max(1 - rgb, 0), classic_weights);
    return 1 - gap * (left / max(dot(gap, classic_weights), 1e-8));
}

// Ray Reconstruction returns a full-range picture. Ease just the light shared
// by all three channels into white. The curve starts at 84% with unit slope
// and maps a neutral 1 to 0.96, leaving room for texture in bright surfaces.
float3 classic_display(float3 rgb) {
    const float rise = max(min(rgb.r, min(rgb.g, rgb.b)) - .84, 0);
    return classic_sample(rgb - rise * rise / (rise + .48));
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

// The signed stack is affine. Replace only its transmitted background.
// The game's reverse subtraction stops at black. For nonnegative transmission
// the ordered result is max(signed stack, same layers blended over black).
// A later glow can then show even after a layer has taken all the light away.
float3 replace_surface(float3 composite, float3 original, float3 lit, float transmission, float3 minimum) {
    return max(minimum, composite + (lit - original) * transmission);
}
