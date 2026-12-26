#include "common.glsl"
#include "style.glsl"
#include "water_surface.glsl"
#include "whirlpool.glsl"
#include "storm_sea.glsl"

in vec3 vWorld;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

uniform mat4 uViewProjection;
uniform vec3 uEye;
uniform vec3 uForward;
uniform mat4 uInvViewProjection;
uniform float uFloorY;
uniform vec2 uViewport;
uniform vec3 uSunDir;
uniform float uHalfSize;
uniform float uRefractiveIndex;
uniform float uSwellHeight; // where all sine waves meet
uniform int uSceneReflection;
uniform int uSceneRefraction;
uniform int uUnderwater;
uniform samplerCube uSky;
uniform sampler2D uReflection;
uniform sampler2D uRefraction;
uniform sampler2D uRefractionDepth;

float fresnel(float cosIncident, float eta) // eta = index on our side / index beyond
{
    float g2 = 1.0 / (eta * eta) - 1.0 + cosIncident * cosIncident;
    if (g2 <= 0.0)
        return 1.0; // total internal reflection
    float g = sqrt(g2);
    float a = (g - cosIncident) / (g + cosIncident);
    float b = (cosIncident * (g + cosIncident) - 1.0) / (cosIncident * (g - cosIncident) + 1.0);
    return 0.5 * a * a * (1.0 + b * b);
}

vec3 scenePoint(vec2 uv)
{
    float depth = texture(uRefractionDepth, uv).r;
    vec4 world = uInvViewProjection * vec4(vec3(uv, depth) * 2.0 - 1.0, 1.0);
    vec3 point = world.xyz / world.w;
    if (depth == 1.0 && uUnderwater == 0)
        point.y = uFloorY; // past the end of the floor
    return point;
}

// Screen position of a world point, pulled back softly so that it stays on the screen.
vec2 screenUv(vec3 point, vec2 uv)
{
    vec4 clip = uViewProjection * vec4(point, 1.0);
    vec2 offset = clip.xy / max(clip.w, 0.1) * 0.5 + 0.5 - uv;
    vec2 room = mix(uv, 1.0 - uv, step(0.0, offset));
    return uv + offset * room / (room + abs(offset) + 1e-5);
}

// A step whose edge is one pixel wide at any distance.
float flatStep(float edge, float x)
{
    float w = max(fwidth(x), 1e-4);
    return smoothstep(edge - w, edge + w, x);
}

// Foam strokes along the crests of the swell: thicker where the crest is higher, torn into pieces.
float swellCrest(vec3 swell)
{
    vec2 travel = normalize(uWaves[0].xy);
    float bend = 0.0; // second derivative along the direction of travel
    for (int i = 0; i < WAVE_COUNT; ++i) {
        float k = dot(uWaves[i].xy, travel);
        bend -= uWaves[i].w * k * k * sin(dot(uWaves[i].xy, vWorld.xz) - uWaves[i].z * uTime);
    }
    float fromCrest = abs(dot(swell.yz, travel) / min(bend, -1e-3)); // world units
    float height = swell.x / max(uSwellHeight, 0.2);
    vec2 p = mat2(travel.x, -travel.y, travel.y, travel.x) * vWorld.xz + vec2(-0.6 * uTime, 0.0);
    float tear = 0.7 * valueNoise(p * vec2(0.7, 0.18)) + 0.3 * valueNoise(p * vec2(2.6, 1.3));
    float width = 0.5 * smoothstep(0.15, 0.7, height) * smoothstep(0.42, 0.62, tear + 0.25 * height);
    fromCrest += 0.3 * valueNoise(p * 2.7) - 0.15; // a ragged edge up close
    float w = max(fwidth(fromCrest), 1e-3);
    return smoothstep(w, -w, fromCrest - width) * step(1e-3, width) * step(bend, 0.0);
}

vec3 skyAt(vec3 direction) { return skyFlash(texture(uSky, direction)); }

void main()
{
    vec2 uv = gl_FragCoord.xy / uViewport;
    vec3 toPoint = vWorld - uEye;
    float distanceToEye = length(toPoint);
    vec3 ray = toPoint / distanceToEye;

    vec3 ripples = uRippleStrength * texture(uRipples, rippleUv(vWorld.xz)).xyz;
    vec3 detail = combineDetail(texture(uHeightMap, detailUvA(vWorld.xz)).xyz, texture(uHeightMap, detailUvB(vWorld.xz)).xyz);
    vec3 swell = swellSurface(vWorld.xz, length(fwidth(vWorld.xz)));
    vec3 broad = swell + ripples + whirlpoolSurface(vWorld.xz);
    vec2 slope = broad.yz + detail.yz;

    float side = uUnderwater == 1 ? -1.0 : 1.0;
    vec3 normal = side * normalize(vec3(-slope.x, 1.0, -slope.y));
    float eta = uUnderwater == 1 ? uRefractiveIndex : 1.0 / uRefractiveIndex;
    float cosView = max(-dot(ray, normal), 0.02);
    float mirror = fresnel(cosView, eta);

    // Reflection. The mirrored image shows a point at the place where the point's
    // mirror image would appear, so follow the bent ray for a typical distance.
    vec3 reflected = reflect(ray, normal);
    reflected.y = side * max(side * reflected.y, 0.02);
    vec3 reflection;
    if (uSceneReflection == 1) {
        vec2 at = screenUv(vWorld + vec3(reflected.x, -reflected.y, reflected.z) * 15.0, uv);
        reflection = texture(uReflection, vec2(at.x, 1.0 - at.y)).rgb;
    } else {
        reflection = uUnderwater == 1 ? WATER_DEEP : skyAt(reflected);
    }

    // Refraction. The finest chop would tear the lines of light on the bottom to shreds: bend by less of it.
    vec2 calm = broad.yz + 0.4 * detail.yz;
    vec3 bent = refract(ray, side * normalize(vec3(-calm.x, 1.0, -calm.y)), eta);
    if (dot(bent, bent) < 0.5)
        bent = ray;
    vec3 transmitted;
    float shore = 0.0;
    float murk = 1.0; // 0 where the bottom shows clearly
    if (uSceneRefraction == 1) {
        // Find where the bent ray meets the scene, starting from the straight one.
        vec3 straight = scenePoint(uv);
        float steepness = max(abs(bent.y), 0.15);
        vec3 hit = straight;
        vec2 at = uv;
        for (int i = 0; i < 2; ++i) {
            float drop = clamp(side * (vWorld.y - hit.y), 0.0, 20.0);
            at = screenUv(vWorld + bent * drop / steepness, uv);
            hit = scenePoint(at);
        }
        if (dot(hit - vWorld, uForward) < 0.0) { // in front of the water: not visible through it
            at = uv;
            hit = straight;
        }
        transmitted = texture(uRefraction, at).rgb;
        if (uUnderwater == 0) {
            float depth = max(vWorld.y - hit.y, 0.0);
            float path = depth / steepness;
            vec3 body = mix(WATER_SHALLOW, WATER_DEEP, smoothstep(0.0, 16.0, depth));
            murk = 1.0 - exp(-0.035 * path - 0.003 * depth * depth);
            transmitted = mix(transmitted, body, murk);
            float lap = 0.9 + 0.5 * sin(uTime * 1.3 + 6.0 * valueNoise(vWorld.xz * 0.15));
            // The distance term keeps foam off wave faces with nothing close behind them.
            float gap = max(vWorld.y - straight.y, 0.2 * distance(straight, vWorld));
            shore = 1.0 - smoothstep(0.6, 0.75, gap / lap + 0.5 * valueNoise(vWorld.xz * 1.7 + uTime * 0.4));
        }
    } else if (uUnderwater == 1) {
        transmitted = skyAt(bent);
    } else {
        // The bent ray as if a bright bottom sent it back up to the sky.
        transmitted = mix(skyAt(vec3(bent.x, -bent.y, bent.z)), WATER_DEEP, 0.7);
    }

    // Over a clear bottom the reflection holds back, so that the light on it can be seen from low cameras too.
    float share = (0.12 + 0.75 * mirror) * mix(0.55, 1.0, smoothstep(0.1, 0.6, murk));
    vec3 color = mix(transmitted, reflection, uUnderwater == 1 ? mirror : share);

    if (uUnderwater == 0) {
        // Flat bands that follow the relief: dots in the troughs, one tone for slopes that face the
        // sunset and one for the backs of the waves, a pale band on the crests.
        float height = swell.x + ripples.x + detail.x;
        color = mix(color, SHADE_INK, 0.45 * halftone(gl_FragCoord.xy, 7.0, 0.55 * smoothstep(0.2, 0.7, murk) * (1.0 - smoothstep(-1.1, 0.4, height))));
        float lean = dot(broad.yz + 0.7 * detail.yz, normalize(uSunDir.xz)); // uphill towards the sun = turned away from it
        float tone = mix(0.25, 1.0, murk); // leaves the web of light on a shallow bottom readable
        color = mix(color, color * vec3(0.66, 0.60, 0.78), tone * flatStep(0.10, lean));
        color = mix(color, color * 1.15 + sunlight() * vec3(0.09, 0.027, 0.022), tone * flatStep(0.10, -lean));
        color = mix(color, color * 1.2 + sunlight() * vec3(0.07, 0.020, 0.03), tone * flatStep(0.55, height));
        // Paper-cut glitter: the reflected ray only has to come near the sun's direction, more loosely in height.
        vec3 flatRay = normalize(reflected * vec3(1.0, 0.45, 1.0));
        vec3 flatSun = normalize(sunInSky(uSunDir) * vec3(1.0, 0.45, 1.0));
        float glint = smoothstep(0.9915, 0.9925, dot(flatRay, flatSun));
        color = mix(color, mix(vec3(1.25, 0.72, 0.26), vec3(1.25, 0.42, 0.12), uMood.x), 0.92 * glint * sunIsOut());
        color = mix(color, vec3(1.6, 1.4, 1.8), 0.9 * uMood.z * boltGlint(vWorld, reflected));
        // Broken foam on tall crests, solid only at the top of a big wave, and a faint line along every ring.
        float patches = smoothstep(0.5, 0.6, valueNoise(vWorld.xz * 0.9 + uTime * 0.5));
        float crest = max(patches * smoothstep(0.35, 0.9, ripples.x), smoothstep(1.8, 2.1, ripples.x + 0.8 * detail.x));
        float ridge = 1.0 - flatStep(0.03, length(ripples.yz));
        // Relative to the surroundings: a passing wave leaves the water raised for a while.
        float local = ripples.x - uRippleStrength * textureLod(uRipples, rippleUv(vWorld.xz), 4.0).x;
        crest = max(crest, 0.5 * ridge * flatStep(0.08, local));
        crest = max(crest, swellCrest(swell));
        vec3 foam = FOAM_COLOR;
        color = mix(color, foam, max(0.85 * max(shore, crest), rainRings(vWorld.xz, distanceToEye)));
        color = whirlpoolColor(color, vWorld.xz);
    }

    color = styleFog(color, skyAt(normalize(vec3(ray.x, mix(0.01, -0.01, uMood.x), ray.z))), distanceToEye);
    // The plane ends here; beyond it only the sky is visible.
    float rim = length(vWorld.xz) / uHalfSize;
    color = mix(color, skyAt(ray), smoothstep(0.6, 0.98, rim));
    if (uUnderwater == 1)
        color = mix(WATER_DEEP, color, exp(-0.03 * distanceToEye));

    fragColor = vec4(color, 1.0);
    // Without the fine detail, which edge detection would turn into noise.
    fragNormal = vec4(side * normalize(vec3(-broad.y, 1.0, -broad.z)) * 0.5 + 0.5, 1.0 - smoothstep(0.4, 0.6, rim)); // no ink on the horizon
}
