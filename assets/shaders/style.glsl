// "Dusk comic" look: flat bands, halftone dots in the shade, purple shadows.
// Every lit surface goes through these functions. Colours are linear RGB.

const vec3 WATER_DEEP = vec3(0.070, 0.018, 0.170);
const vec3 WATER_SHALLOW = vec3(0.560, 0.100, 0.200);
const vec3 FOAM_COLOR = vec3(1.000, 0.860, 0.640);
const vec3 SHADE_INK = vec3(0.022, 0.006, 0.055);

// Coverage of a 45 degree dot screen; amount 0 = blank, 1 = solid.
float halftone(vec2 fragCoord, float cell, float amount)
{
    vec2 p = mat2(0.7071, -0.7071, 0.7071, 0.7071) * fragCoord / cell;
    float d = length(fract(p) - 0.5);
    float radius = 0.72 * sqrt(clamp(amount, 0.0, 1.0));
    float aa = 0.7 / cell;
    return smoothstep(radius + aa, radius - aa, d) * step(0.001, amount);
}

// How far something in the way of the player's aim opens up, 0 to 1: used as the amount of a
// dot screen, it gives a soft round window. aim is a unit vector from the eye, or zero for none.
float aimOpening(vec3 aim, vec3 fromEye)
{
    return aim == vec3(0.0) ? 0.0 : smoothstep(0.982, 0.997, dot(aim, normalize(fromEye)));
}

// n, v, l are unit vectors from the surface; shadow is 0 (in shadow) to 1.
vec3 styleShade(vec3 albedo, vec3 n, vec3 v, vec3 l, float shadow, vec2 fragCoord)
{
    float light = dot(n, l) * 0.5 + 0.5;
    light = mix(min(light, 0.42), light, shadow);
    vec3 lit = albedo * vec3(1.30, 1.02, 0.80);
    vec3 shade = albedo * vec3(0.52, 0.36, 0.60) + vec3(0.012, 0.004, 0.022);
    vec3 color = mix(shade, lit, smoothstep(0.55, 0.57, light));
    // Dots grow towards the dark side and reach a little into the lit side.
    float ink = 0.62 * (1.0 - smoothstep(0.18, 0.66, light));
    color = mix(color, mix(SHADE_INK, albedo * 0.18, 0.5), 0.75 * halftone(fragCoord, 6.0, ink));
    // Rim of sunset on the outline facing the sun.
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0) * max(dot(n, l), 0.0) * shadow;
    return color + vec3(1.0, 0.42, 0.14) * step(0.28, rim) * 0.55;
}

vec3 styleFog(vec3 color, vec3 skyAtHorizon, float distanceToEye)
{
    return mix(color, skyAtHorizon, smoothstep(180.0, 700.0, distanceToEye) * 0.75);
}
