// Light and colours of the picture. The "dusk comic" look has flat bands, halftone dots in the shade and purple
// shadows. The pencil and the woodblock style begin with the same shapes and get their strokes in drawn.glsl; the
// realistic one has a light of its own. Every lit surface goes through these functions. Colours are linear RGB. Needs common.glsl.

// The light of the evening: three values for the golden sun, the last glow and the storm, which fade
// into each other. uMood.x is 1 during the storm as well.
vec3 byMood(vec3 sunset, vec3 dusk, vec3 storm) { return mix(mix(sunset, dusk, uMood.x), storm, uMood.y); }
float byMood(float sunset, float dusk, float storm) { return mix(mix(sunset, dusk, uMood.x), storm, uMood.y); }

#include "realistic.glsl"

// Where the sun is drawn: at dusk it sinks into the sea. Its light keeps the direction that the shadow maps were made for.
vec3 sunInSky(vec3 sunDir) { return normalize(vec3(sunDir.x, mix(sunDir.y, -0.10, uMood.x), sunDir.z)); }

// 0 once the front of a storm has covered it.
float sunIsOut() { return 1.0 - smoothstep(0.1, 0.4, uMood.y); }

// What is left of its light, for glows that a shader adds by itself.
vec3 sunlight() { return byMood(vec3(1.0), vec3(0.55, 0.42, 0.62), vec3(0.24, 0.24, 0.42)); }

// Not global variables: the shader compiler of macOS crashes when a function gives them their value.
#define WATER_DEEP waterDeep()
#define WATER_SHALLOW waterShallow()
#define FOAM_COLOR foamColor()
vec3 waterDeep()
{
    if (uStyle == STYLE_REALISTIC)
        return byMood(vec3(0.010, 0.040, 0.062), vec3(0.009, 0.026, 0.052), vec3(0.018, 0.042, 0.054));
    if (uStyle == STYLE_WOODBLOCK) // Prussian blue
        return byMood(vec3(0.018, 0.070, 0.180), vec3(0.012, 0.045, 0.130), vec3(0.012, 0.036, 0.095));
    return byMood(vec3(0.070, 0.018, 0.170), vec3(0.036, 0.010, 0.120), vec3(0.020, 0.008, 0.078));
}
vec3 waterShallow()
{
    if (uStyle == STYLE_REALISTIC)
        return byMood(vec3(0.040, 0.170, 0.170), vec3(0.030, 0.090, 0.110), vec3(0.042, 0.098, 0.105));
    if (uStyle == STYLE_WOODBLOCK)
        return byMood(vec3(0.150, 0.360, 0.420), vec3(0.080, 0.200, 0.280), vec3(0.060, 0.160, 0.220));
    return byMood(vec3(0.560, 0.100, 0.200), vec3(0.270, 0.045, 0.165), vec3(0.120, 0.040, 0.140));
}
vec3 foamColor()
{
    if (uStyle == STYLE_REALISTIC)
        return byMood(vec3(0.950, 0.780, 0.640), vec3(0.460, 0.420, 0.500), vec3(0.420, 0.465, 0.510));
    if (uStyle == STYLE_WOODBLOCK) // bare paper
        return byMood(vec3(0.950, 0.880, 0.720), vec3(0.620, 0.600, 0.550), vec3(0.620, 0.620, 0.560));
    return byMood(vec3(1.000, 0.860, 0.640), vec3(0.720, 0.460, 0.560), vec3(0.420, 0.370, 0.560));
}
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
    float dots = (1.0 - smoothstep(radius - aa, radius + aa, d)) * step(0.001, amount);
    // Cells of two or three pixels only flicker: use the tone that the dots add up to.
    float tone = min(PI * radius * radius, 1.0);
    return mix(tone, dots, smoothstep(2.0, 3.5, cell));
}

// Dots that belong to the comic style, or the tone that they add up to in all others.
float comicDots(vec2 fragCoord, float cell, float amount)
{
    return uStyle == STYLE_COMIC ? halftone(fragCoord, cell, amount) : clamp(amount, 0.0, 1.0);
}

// How far something in the way of the player's aim opens up, 0 to 1: used as the amount of a
// dot screen, it gives a soft round window. aim is a unit vector from the eye, or zero for none.
float aimOpening(vec3 aim, vec3 fromEye)
{
    return aim == vec3(0.0) ? 0.0 : smoothstep(0.982, 0.997, dot(aim, normalize(fromEye)));
}

// 1 where the surface turns away from the viewer, 0 where it faces him. Not with pow(): rounding can bring the
// dot product above 1, and a power of a negative number is no number.
float rimOf(vec3 n, vec3 v)
{
    float away = clamp(1.0 - dot(n, v), 0.0, 1.0);
    return away * away * away;
}

// n, v, l are unit vectors from the surface; shadow is 0 (in shadow) to 1.
vec3 styleShade(vec3 albedo, vec3 n, vec3 v, vec3 l, float shadow, vec2 fragCoord)
{
    if (uStyle == STYLE_REALISTIC)
        return realShade(albedo, n, v, l, shadow, 0.9, 0.0);
    bool print = uStyle == STYLE_WOODBLOCK;
    if (print) // plant and earth colours, a little greyer than ours
        albedo = mix(albedo, dot(albedo, vec3(0.3, 0.6, 0.1)) * vec3(1.15, 1.0, 0.75), 0.25);
    // Under the clouds of a storm the light comes from above, and shadows are only a tone.
    float direct = mix(shadow, 1.0, uMood.y);
    vec3 from = normalize(l + vec3(0.0, 0.9 * uMood.y, 0.0));
    float light = dot(n, from) * 0.5 + 0.5;
    light = mix(min(light, 0.42), light, direct);
    vec3 lit = albedo * byMood(vec3(1.30, 1.02, 0.80), vec3(0.74, 0.50, 0.58), vec3(0.37, 0.34, 0.50));
    if (print)
        lit = albedo * byMood(vec3(1.18, 1.10, 0.92), vec3(0.80, 0.75, 0.70), vec3(0.62, 0.64, 0.62));
    vec3 shade = albedo * byMood(vec3(0.52, 0.36, 0.60), vec3(0.27, 0.19, 0.43), vec3(0.17, 0.14, 0.32))
               + byMood(vec3(0.012, 0.004, 0.022), vec3(0.008, 0.003, 0.020), vec3(0.006, 0.003, 0.018));
    if (print)
        shade = albedo * byMood(vec3(0.50, 0.55, 0.62), vec3(0.36, 0.40, 0.48), vec3(0.30, 0.34, 0.40));
    // The sky opposite the sun lights what looks away from it: one more band, so that the shaded
    // side keeps its form. Cast shadows on level ground stay as dark as before.
    float fill = dot(n, normalize(vec3(-l.x, 0.45, -l.z))) * 0.5 + 0.5;
    fill = band(0.76, 0.78, fill);
    shade += fill * (albedo * byMood(vec3(0.25, 0.20, 0.28), vec3(0.12, 0.10, 0.20), vec3(0.08, 0.08, 0.14))
                     + byMood(vec3(0.016, 0.007, 0.027), vec3(0.009, 0.005, 0.022), vec3(0.006, 0.004, 0.016)));
    vec3 color = mix(shade, lit, band(0.55, 0.57, light));
    // Dots grow towards the dark side and reach a little into the lit side.
    float ink = 0.62 * (1.0 - smoothstep(0.18, 0.66, light)) * (1.0 - 0.6 * fill);
    ink = max(ink, 0.30 * (direct - shadow));
    color = mix(color, mix(SHADE_INK, albedo * 0.18, 0.5) * byMood(1.0, 0.7, 0.45), (0.75 - 0.2 * fill) * halftone(fragCoord, 6.0, uComic.y * ink));
    // Rim of sunset on the outline facing the sun; in the storm a cold one.
    float rim = rimOf(n, v) * max(dot(n, l), 0.0) * direct;
    color += byMood(vec3(0.55, 0.23, 0.077), vec3(0.50, 0.13, 0.085), vec3(0.15, 0.12, 0.27)) * step(0.28, rim);
    // Lightning behind it all: only a silhouette is left.
    return mix(color, color * vec3(0.07, 0.055, 0.085), uMood.z);
}

// The haze of rain, and what lightning makes of it.
vec3 stormHaze()
{
    if (uStyle == STYLE_REALISTIC)
        return mix(vec3(0.185, 0.205, 0.225), vec3(0.34, 0.38, 0.45), uMood.z);
    if (uStyle == STYLE_WOODBLOCK)
        return mix(vec3(0.18, 0.23, 0.26), vec3(0.30, 0.36, 0.40), uMood.z);
    return mix(vec3(0.115, 0.050, 0.150), vec3(0.100, 0.060, 0.200), uMood.z);
}

// The sky while lightning lights the clouds from behind. sky.a = how thin they are.
vec3 skyFlash(vec4 sky)
{
    if (uStyle == STYLE_REALISTIC)
        return sky.rgb * (1.0 + 1.6 * uMood.z);
    vec3 glow = sky.a < 0.5 ? mix(vec3(0.17, 0.10, 0.36), vec3(0.36, 0.25, 0.66), 2.0 * sky.a)
                            : mix(vec3(0.36, 0.25, 0.66), vec3(0.66, 0.52, 1.02), 2.0 * sky.a - 1.0);
    if (uStyle == STYLE_WOODBLOCK)
        glow = dot(glow, vec3(0.4, 0.4, 0.2)) * vec3(1.15, 1.10, 0.90);
    return mix(sky.rgb, glow, uMood.z);
}

// Never so thick that the sea and the sky meet without a line.
vec3 styleFog(vec3 color, vec3 skyAtHorizon, float distanceToEye)
{
    if (uStyle == STYLE_REALISTIC) {
        float haze = mix(0.75 * (1.0 - exp(-distanceToEye / 900.0)), 0.80 * (1.0 - exp(-distanceToEye / 300.0)), uMood.y);
        return mix(color, mix(skyAtHorizon, stormHaze(), uMood.y), haze);
    }
    float air = mix(0.35 * (1.0 - exp(-distanceToEye / 1500.0)), 0.62 * smoothstep(70.0, 420.0, distanceToEye), uMood.y);
    return mix(color, mix(skyAtHorizon, stormHaze(), uMood.y), air);
}
