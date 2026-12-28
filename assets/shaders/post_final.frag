#include "common.glsl"
#include "dither.glsl"

in vec2 vUv;
out vec4 oColor;

const int DASH_SPEED_LINES = 0;
const int DASH_RADIAL_BLUR = 1;
const int DASH_CHROMATIC_WARP = 2;

uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uBloomStrength;
uniform float uExposure;
uniform bool uTonemap;
uniform int uDashStyle;
uniform float uDash; // 0..1
uniform float uTime;
uniform float uAspect;

vec3 radialBlur(vec2 fromCenter)
{
    const int COUNT = 14;
    // Less in the realistic style, where a player who never chose the blur has to aim through it.
    float strength = uStyle == STYLE_REALISTIC ? 0.10 : 0.22;
    float reach = strength * uDash * smoothstep(0.08, 0.75, length(fromCenter * vec2(uAspect, 1.0)) * 1.3);
    float jitter = hash12(gl_FragCoord.xy);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < COUNT; ++i) {
        float t = (float(i) + jitter) / float(COUNT);
        sum += texture(uScene, 0.5 + fromCenter * (1.0 - reach * t)).rgb;
    }
    return sum / float(COUNT);
}

vec3 chromaticWarp(vec2 fromCenter)
{
    // Pull the picture inwards more at the rim, with a different amount per colour.
    float r2 = dot(fromCenter, fromCenter);
    float pulse = 1.0 + 0.12 * sin(uTime * 23.0);
    float bend = 0.55 * uDash * r2 * pulse;
    float split = 0.10 * uDash * r2 * pulse;
    return vec3(texture(uScene, 0.5 + fromCenter * (1.0 - bend)).r,
                texture(uScene, 0.5 + fromCenter * (1.0 - bend - split)).g,
                texture(uScene, 0.5 + fromCenter * (1.0 - bend - 2.0 * split)).b);
}

// Coverage of white wedges that point at the centre and are redrawn 12 times a second.
float speedLines(vec2 fromCenter)
{
    vec2 p = fromCenter * vec2(uAspect, 1.0);
    float radius = length(p);
    float frameSeed = floor(uTime * 12.0);
    float coverage = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        float count = layer == 0 ? 70.0 : 150.0;
        float a = (atan(p.y, p.x) / (2.0 * PI) + 0.5) * count;
        float id = floor(a);
        vec2 seed = vec2(id + 311.0 * float(layer), frameSeed);
        float present = step(hash12(seed), 0.45);
        float start = mix(0.90, 0.32, sqrt(uDash)) + 0.35 * hash12(seed + 57.0);
        float halfWidth = 0.42 * smoothstep(start, start + 0.55, radius);
        float offset = abs(fract(a) - 0.5);
        float aa = 0.75 * fwidth(radius) * count / (2.0 * PI * max(radius, 1e-3));
        coverage = max(coverage, present * (1.0 - smoothstep(halfWidth - aa, halfWidth + aa, offset)) * step(start, radius));
    }
    return coverage * min(uDash * 3.0, 1.0);
}

// Keeps colours below the knee as authored and rolls brighter ones off towards white.
vec3 tonemap(vec3 c)
{
    if (uStyle == STYLE_REALISTIC) { // like film (Narkowicz's fit of the ACES curve): deep shadows, soft highlights
        c *= 0.72;
        return clamp(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    }
    const float knee = 0.75;
    vec3 over = max(c - knee, 0.0);
    return min(c, vec3(knee)) + (1.0 - knee) * (1.0 - exp(-over / (1.0 - knee)));
}

vec3 linearToSrgb(vec3 c)
{
    return mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

// What the comic style shows at a place, before any effect of the dash.
vec3 displayed(vec2 uv)
{
    vec3 color = uExposure * (texture(uScene, uv).rgb + uBloomStrength * texture(uBloom, uv).rgb);
    return linearToSrgb(clamp(uTonemap ? tonemap(color) : color, 0.0, 1.0));
}

#include "drawn.glsl"

void main()
{
    vec2 fromCenter = vUv - 0.5;
    if (uStyle == STYLE_PENCIL || uStyle == STYLE_WOODBLOCK) {
        vec3 drawing = uStyle == STYLE_PENCIL ? pencilDrawing(vUv) : woodblockPrint(vUv);
        if (uDash > 0.0)
            drawing = mix(drawing, vec3(0.965, 0.945, 0.895), 0.9 * speedLines(fromCenter));
        oColor = vec4(dither(drawing), 1.0);
        return;
    }
    vec3 color;
    if (uDash > 0.0 && uDashStyle == DASH_RADIAL_BLUR)
        color = radialBlur(fromCenter);
    else if (uDash > 0.0 && uDashStyle == DASH_CHROMATIC_WARP)
        color = chromaticWarp(fromCenter);
    else
        color = texture(uScene, vUv).rgb;

    if (uBloomStrength > 0.0)
        color += uBloomStrength * texture(uBloom, vUv).rgb;
    color *= uExposure;
    if (uTonemap)
        color = tonemap(color);
    if (uDash > 0.0 && uDashStyle == DASH_SPEED_LINES)
        color = mix(color, vec3(1.0), 0.9 * speedLines(fromCenter));
    oColor = vec4(dither(linearToSrgb(clamp(color, 0.0, 1.0))), 1.0);
}
