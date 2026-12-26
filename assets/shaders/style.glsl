// "Dusk comic" look: flat bands, halftone dots in the shade, purple shadows.
// Every lit surface goes through these functions. Colours are linear RGB. Needs common.glsl.

const vec3 WATER_DEEP = vec3(0.070, 0.018, 0.170);
const vec3 WATER_SHALLOW = vec3(0.560, 0.100, 0.200);
const vec3 FOAM_COLOR = vec3(1.000, 0.860, 0.640);
const vec3 SHADE_INK = vec3(0.022, 0.006, 0.055);

// Pixels of the render target per 1/720 of the picture height. Patterns in screen space use it to
// cover the same share of the picture at every resolution.
uniform float uPixelScale = 1.0;

// The comic look can be taken apart for comparison: x = flat bands, y = halftone dots, 1 = on.
uniform vec2 uComic = vec2(1.0);

// The step from one band to the next, or a soft change without bands.
float band(float from, float to, float x) { return mix(smoothstep(from - 0.3, to + 0.3, x), smoothstep(from, to, x), uComic.x); }

// Coverage of a 45 degree dot screen; amount 0 = blank, 1 = solid. The cell size counts in pixels at 720p.
float halftone(vec2 fragCoord, float cell, float amount)
{
    cell *= uPixelScale;
    vec2 p = mat2(0.7071, -0.7071, 0.7071, 0.7071) * fragCoord / cell;
    float d = length(fract(p) - 0.5);
    float radius = 0.72 * sqrt(clamp(amount, 0.0, 1.0));
    float aa = 0.7 / cell;
    float dots = smoothstep(radius + aa, radius - aa, d) * step(0.001, amount);
    // Cells of two or three pixels only flicker: use the tone that the dots add up to.
    float tone = min(PI * radius * radius, 1.0);
    return mix(tone, dots, smoothstep(2.0, 3.5, cell));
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
    // The sky opposite the sun lights what looks away from it: one more band, so that the shaded
    // side keeps its form. Cast shadows on level ground stay as dark as before.
    float fill = dot(n, normalize(vec3(-l.x, 0.45, -l.z))) * 0.5 + 0.5;
    fill = band(0.76, 0.78, fill);
    shade += fill * (albedo * vec3(0.25, 0.20, 0.28) + vec3(0.016, 0.007, 0.027));
    vec3 color = mix(shade, lit, band(0.55, 0.57, light));
    // Dots grow towards the dark side and reach a little into the lit side.
    float ink = 0.62 * (1.0 - smoothstep(0.18, 0.66, light)) * (1.0 - 0.6 * fill);
    color = mix(color, mix(SHADE_INK, albedo * 0.18, 0.5), (0.75 - 0.2 * fill) * halftone(fragCoord, 6.0, uComic.y * ink));
    // Rim of sunset on the outline facing the sun.
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0) * max(dot(n, l), 0.0) * shadow;
    return color + vec3(1.0, 0.42, 0.14) * step(0.28, rim) * 0.55;
}

vec3 styleFog(vec3 color, vec3 skyAtHorizon, float distanceToEye)
{
    return mix(color, skyAtHorizon, smoothstep(180.0, 700.0, distanceToEye) * 0.75);
}
