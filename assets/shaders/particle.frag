#include "common.glsl"
#include "sky.glsl"
#include "style.glsl"

in vec2 vCorner;
flat in vec3 vCenter;
flat in float vRadius;
flat in vec4 vColor;
flat in float vGlow;
flat in vec3 vShape;
flat in vec3 vAxisX;
flat in vec3 vAxisY;
flat in float vTail;

layout(location = 0) out vec4 oColor; // premultiplied; alpha 0 adds light

uniform sampler2D uSceneDepth;
uniform vec4 uDepthToView;
uniform bool uOrtho;
uniform vec3 uEye;
uniform vec3 uViewBack;
uniform vec3 uSunDirection;
uniform vec3 uAim; // see aimOpening()

float viewDistance(float depth)
{
    float ndc = depth * 2.0 - 1.0;
    return -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
}

void main()
{
    bool square = vShape.y < 0.0;
    bool water = vShape.y == 0.0 && vShape.z == 0.0;
    // A fast drop of water has a round front and a pointed tail.
    vec2 p = vec2(vCorner.x, vCorner.y / pow(max(0.5 + 0.5 * vCorner.x, 0.001), vTail));
    float r = square ? max(abs(p.x), abs(p.y)) : length(p);
    // A lumpy rim makes puffs look hand drawn.
    float angle = atan(vCorner.y, vCorner.x + 1e-6); // without the sum there is no angle in the very middle
    float rim = 1.0 - max(vShape.y, 0.0) * (0.5 + 0.5 * sin(angle * 5.0 + vShape.x * 40.0) * cos(angle * 3.0 - vShape.x * 17.0));
    float d = r / rim;
    float aa = fwidth(r) * 1.5;
    float coverage = 1.0 - smoothstep(1.0 - aa, 1.0, d);

    // The framebuffer has no depth attachment here, so this is also the depth test.
    float scene = viewDistance(texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r);
    float gap = scene - viewDistance(gl_FragCoord.z);
    coverage *= smoothstep(0.0, 0.8 * vRadius, gap);
    // Smoke of the own engine opens like the cars do; what happens at the target stays.
    vec3 fromEye = vCenter + vRadius * (vAxisX * vCorner.x + vAxisY * vCorner.y) - uEye;
    float opening = aimOpening(uAim, fromEye) * (1.0 - smoothstep(45.0, 65.0, length(fromEye)));
    coverage *= 1.0 - halftone(gl_FragCoord.xy, 8.0, opening);
    if (coverage <= 0.0)
        discard;

    vec3 v = uOrtho ? uViewBack : normalize(uEye - vCenter);
    vec3 n = normalize(vAxisX * p.x + vAxisY * p.y + uViewBack * sqrt(max(1.0 - d * d, 0.0)));
    if (water)
        n = normalize(n + uSunDirection); // light goes through water, so only the far edge of a drop is dark
    vec3 lit = styleShade(vColor.rgb, n, v, uSunDirection, 1.0, gl_FragCoord.xy);
    if (vShape.y > 0.0) {
        // The lower part of a puff is a tone darker, with an edge of curls: in full light it would be a blank disc.
        float curls = abs(sin(vCorner.x * 4.2 + vShape.x * 23.0));
        lit = mix(lit, lit * vec3(0.80, 0.62, 0.74), band(0.30, 0.34, -vCorner.y - 0.22 * curls));
    }
    vec3 color = mix(lit, vColor.rgb * (d < 0.6 ? 1.0 : 0.7), vGlow);
    if (!uOrtho) {
        vec3 horizon = skyBands(normalize(vec3(-v.x, 0.02, -v.z)), uSunDirection);
        color = styleFog(color, horizon, distance(uEye, vCenter));
    }
    float alpha = coverage * vColor.a;
    oColor = vec4(color * alpha, alpha * (1.0 - vShape.z));
}
