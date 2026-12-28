// The world as an uncoloured page of a comic. Colour comes back in round spots on the sea, and in the sky
// from the horizon upwards. Runs before the outlines and the particles, which keep their colours.
#include "common.glsl"

in vec2 vUv;
out vec4 oColor;

const int MOST_SPOTS = 96;

uniform sampler2D uScene;
uniform sampler2D uDepth;
uniform mat4 uToWorld;       // from clip coordinates
uniform vec3 uEye;
uniform float uPaper;        // 0..1, how much of the colour is missing outside the spots
uniform float uPage;         // 0..1, and everywhere
uniform float uSkyInk;       // 0..1, how high the colour has climbed
uniform int uSpotCount;
uniform vec3 uSpots[MOST_SPOTS]; // x, z and radius
uniform float uDotScale;     // pixels per 1/720 of the height
uniform float uPageTime;

float smoothNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x), mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y);
}

void main()
{
    vec3 color = texelFetch(uScene, ivec2(gl_FragCoord.xy), 0).rgb;
    float depth = texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r;
    vec4 far = uToWorld * vec4(vUv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec3 world = far.xyz / far.w;

    float inked = -1e3; // how far inside of the colour, in world units
    float rim = 0.0;
    if (depth >= 1.0) {
        vec3 way = normalize(world - uEye);
        float ragged = 0.10 * (smoothNoise(way.xz * 7.0 + 3.0) - 0.5) + 0.04 * (smoothNoise(way.xz * 31.0) - 0.5);
        inked = 60.0 * (uSkyInk * 1.25 - 0.1 - max(way.y, 0.0) + ragged);
    } else {
        float ragged = 11.0 * (smoothNoise(world.xz * 0.11) - 0.5) + 5.0 * (smoothNoise(world.xz * 0.43 + 0.15 * uPageTime) - 0.5);
        for (int i = 0; i < uSpotCount; ++i)
            inked = max(inked, uSpots[i].z - distance(world.xz, uSpots[i].xy));
        inked += ragged;
        if (uSpotCount == 0)
            inked = -1e3;
    }
    float colored = smoothstep(0.0, 1.2, inked);
    rim = smoothstep(-2.2, -1.2, inked) * (1.0 - smoothstep(0.0, 1.2, inked)); // the wet edge of the ink

    // Paper, dots for the shade and solid ink for what is nearly black.
    float light = pow(clamp(dot(color, vec3(0.30, 0.55, 0.15)) * 1.5, 0.0, 1.0), 0.42);
    vec2 grid = mat2(0.7071, -0.7071, 0.7071, 0.7071) * gl_FragCoord.xy / (7.0 * uDotScale);
    float dotSize = length(fract(grid) - 0.5);
    float shade = clamp(1.35 * (0.68 - light), 0.0, 0.62);
    float dots = 1.0 - smoothstep(shade * 1.05 - 0.09, shade * 1.05 + 0.03, dotSize);
    vec3 paper = vec3(0.90, 0.83, 0.68) * (0.96 + 0.04 * smoothNoise(gl_FragCoord.xy * 0.35 / uDotScale));
    vec3 ink = vec3(0.095, 0.065, 0.13);
    vec3 drawn = mix(paper, mix(paper, ink, 0.62), shade > 0.03 ? dots : 0.0);
    drawn = mix(ink, drawn, smoothstep(0.10, 0.17, light));
    if (uStyle == STYLE_REALISTIC) { // no lines there that could show the shapes: an old photograph
        float grey = dot(color, vec3(0.30, 0.55, 0.15));
        drawn = 0.92 * pow(clamp(1.25 * grey, 0.0, 1.0), 0.72) * vec3(1.0, 0.90, 0.74) + vec3(0.012, 0.009, 0.008);
    }

    float missing = max(uPaper * (1.0 - colored), uPage);
    color = mix(color, drawn, missing);
    color = mix(color, ink, 0.85 * rim * uPaper * (1.0 - uPage) * step(depth, 0.99999));
    oColor = vec4(color, 1.0);
}
