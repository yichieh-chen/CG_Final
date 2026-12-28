#include "common.glsl"
#include "sky.glsl"
#include "style.glsl"
#include "scene.glsl"
#include "beam.glsl"

const int MATERIAL_PLAIN = 0;
const int MATERIAL_TERRAIN = 1;
const int MATERIAL_ROCK = 2;
const int MATERIAL_METAL = 3;
const int MATERIAL_EMISSIVE = 4;
const int MATERIAL_CAVE = 5;
const int MATERIAL_INK = 6;
const int MATERIAL_MARKER = 7; // a flat sign that brings its own outline
const int MATERIAL_RAIL = 8;   // metal, which turns to ink far away
const int MATERIAL_STICKER = 9; // a picture on the train

in vec3 vWorldPosition;
in vec3 vSway;
in vec3 vLocalPosition;
in vec3 vLocalNormal;
in vec4 vColor;
in vec2 vUv;
flat in mat3 vLocalToWorld;
flat in float vFacing;

layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormal;

uniform int uMaterial;
uniform vec3 uEye;
uniform vec3 uViewBack;   // from the scene towards the viewer
uniform bool uOrtho;
uniform vec3 uSunDirection;
uniform int uShading = 2; // how much work goes into a pixel: 2 = all of it, 1 = less, 0 = least; see RenderBudget

uniform bool uUseShadow;
uniform sampler2DShadow uShadowMap;
uniform mat4 uLightMatrix;
uniform float uShadowTexelWorld;
uniform sampler2DShadow uNearShadowMap; // finer, around the place that the camera looks at
uniform mat4 uNearLightMatrix;
uniform float uNearShadowTexelWorld;

uniform bool uUseCaustics;
uniform sampler2D uCaustics;
uniform vec3 uCausticsArea; // centre x and z, half size

uniform sampler2D uRockNormal;
uniform float uRockRelief; // how strong it is, 0 = off

uniform sampler2D uCaveRelief; // rgb: tangent-space normal, a: height, 1 = the surface of the mesh
uniform float uCaveTile;       // side of the square that the texture covers
uniform float uCaveDepth;
uniform bool uParallax;

uniform mat4 uHeadlightMatrix;
uniform vec3 uHeadlightPosition;
uniform vec3 uHeadlightColor;  // times intensity; zero = off
uniform float uHeadlightRange;
uniform sampler2D uHeadlightCookie; // 0.5 on the outline of the sign, more outside it
uniform mat4 uHeadlightShadowMatrix; // may be a few frames old
uniform sampler2DShadow uHeadlightShadow;

uniform sampler2D uPicture; // of a sticker, sRGB

uniform bool uCreature;
uniform float uDissolve;
uniform vec3 uDissolveGlow;
uniform vec3 uAim; // see aimOpening()

// The place of the sign in the spot, in radii of the spot: straight ahead of the lamp, which itself looks down.
const float SIGN_HEIGHT = 0.42;
const float SIGN_SIZE = 0.45;

bool insideMap(vec3 ndc) { return all(lessThan(abs(ndc), vec3(1.0))); }

// Mean over a square of samples in a shadow map. The number per side is always a constant, so the loops can be unrolled.
float shadowSquare(sampler2DShadow map, vec3 p, int side)
{
    float texel = 1.0 / float(textureSize(map, 0).x);
    vec2 first = vec2(-0.5 * float(side - 1));
    float sum = 0.0;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            sum += textureLod(map, vec3(p.xy + (first + vec2(x, y)) * texel, p.z), 0.0);
    return sum / float(side * side);
}

// Share of the light that gets past the casters in a shadow map, at normalised device coordinates.
float shadowTaps(sampler2DShadow map, vec3 ndc)
{
    vec3 p = ndc * 0.5 + 0.5;
    return uShading < 2 ? shadowSquare(map, p, 2) : shadowSquare(map, p, 3);
}

float sunVisibility(vec3 worldNormal)
{
    if (!uUseShadow)
        return 1.0;
    // Move the lookup off the surface, further when the light grazes it.
    float cosine = clamp(dot(worldNormal, uSunDirection), 0.0, 1.0);
    vec3 offset = worldNormal * (0.5 + 2.0 * sqrt(1.0 - cosine * cosine));
    vec3 near = (uNearLightMatrix * vec4(vWorldPosition + offset * uNearShadowTexelWorld, 1.0)).xyz;
    float fine = insideMap(near) ? 1.0 - smoothstep(0.88, 0.98, max(abs(near.x), abs(near.y))) : 0.0;
    float light = 1.0;
    if (fine < 1.0) {
        // Trees stand still in this map, see SceneRenderer: look where the point would be without the wind.
        vec3 far = (uLightMatrix * vec4(vWorldPosition - vSway + offset * uShadowTexelWorld, 1.0)).xyz;
        light = insideMap(far) ? shadowTaps(uShadowMap, far) : 1.0;
    }
    return fine > 0.0 ? mix(light, shadowTaps(uNearShadowMap, near), fine) : light;
}

vec3 triplanarWeights(vec3 n)
{
    vec3 w = pow(abs(n), vec3(4.0));
    if (uShading < 2) // mostly one direction is enough, see triplanarNoise()
        w = max(w - 0.12 * (w.x + w.y + w.z), 0.0);
    return w / (w.x + w.y + w.z);
}

// Two octaves of fbm(), and the other two as grey as they are on average.
float coarseNoise(vec2 p) { return 0.5 * valueNoise(p) + 0.25 * valueNoise(p * 2.03 + 7.1) + 0.09375; }

float planeNoise(vec2 p) { return uShading > 0 ? fbm(p) : coarseNoise(p); }

float triplanarNoise(vec3 p, vec3 w)
{
    float sum = 0.0;
    if (w.x > 0.0)
        sum += w.x * planeNoise(p.zy);
    if (w.y > 0.0)
        sum += w.y * planeNoise(p.xz);
    if (w.z > 0.0)
        sum += w.z * planeNoise(p.xy);
    return sum;
}

// Detail on top of the vertex colour: patchy ground where it is flat, layered
// cliffs where it is steep, ripple marks and a wet band around the waterline.
vec3 terrainAlbedo(vec3 base, vec3 p, vec3 n, float height)
{
    vec3 w = triplanarWeights(n);
    float broad = triplanarNoise(p * 0.12, w);
    float fine = triplanarNoise(p * 0.9 + 40.0, w);

    float patches = 0.86 + 0.16 * smoothstep(0.42, 0.47, broad) + 0.10 * smoothstep(0.52, 0.56, fine);
    vec3 ground = base * patches;

    float ripples = smoothstep(0.35, 0.65, 0.5 + 0.5 * sin(p.x * 1.1 + p.z * 1.7 + 9.0 * broad));
    vec3 sand = base * mix(0.95, 1.03, ripples);

    float layer = fract(height * 0.28 + 1.6 * broad);
    float strata = mix(0.72, 1.0, smoothstep(0.08, 0.16, layer)) * mix(0.88, 1.08, smoothstep(0.45, 0.55, fine));
    float grey = dot(base, vec3(0.35, 0.45, 0.20));
    vec3 cliff = mix(base, vec3(1.08, 0.98, 0.90) * grey, 0.65) * strata;

    vec3 color = mix(sand, ground, smoothstep(2.0, 4.0, height + 3.0 * (broad - 0.5)));
    float steepness = 1.0 - n.y + 0.25 * (fine - 0.5);
    color = mix(color, cliff, smoothstep(0.26, 0.36, steepness));
    float wetLine = 0.9 + 1.2 * (broad - 0.5);
    return color * mix(0.72, 1.0, smoothstep(wetLine, wetLine + 0.35, height));
}

// Tangent-space normals from three projections, each swizzled onto its axis.
vec3 rockNormal(vec3 p, vec3 n)
{
    const float scale = 0.16;
    vec3 w = triplanarWeights(n);
    vec2 dx = texture(uRockNormal, p.zy * scale).xy * 2.0 - 1.0;
    vec2 dy = texture(uRockNormal, p.xz * scale + 0.37).xy * 2.0 - 1.0;
    vec2 dz = texture(uRockNormal, p.xy * scale + 0.71).xy * 2.0 - 1.0;
    vec3 bump = w.x * vec3(0.0, dx.y, dx.x) + w.y * vec3(dy.x, 0.0, dy.y) + w.z * vec3(dz.x, dz.y, 0.0);
    return normalize(n + uRockRelief * bump);
}

struct Relief {
    vec3 normal;    // world space
    vec3 albedo;
    float sun;      // 0 where other stones keep the light away
    float headlight;
};

float caveHeight(vec2 uv, float lod)
{
    return textureLod(uCaveRelief, uv / uCaveTile, lod).a;
}

// Follows a ray from a point in the relief towards a light. Soft at its edge, but still a shape of its own.
float reliefLight(vec2 uv, float height, vec3 toLight, float depth, float lod)
{
    if (toLight.z <= 0.0)
        return 0.0;
    int steps = 2 + 6 * uShading;
    // A light that grazes the wall would cast endless shadows; stop them at a length that still reads as one stone.
    vec2 run = toLight.xy * min(depth * (1.0 - height) / max(toLight.z, 0.02), 1.6 / max(length(toLight.xy), 0.001));
    float blocked = 0.0;
    for (int i = 1; i < steps; ++i) {
        float t = float(i) / float(steps);
        blocked = max(blocked, caveHeight(uv + run * t, lod) - mix(height, 1.0, t));
    }
    return 1.0 - smoothstep(0.02, 0.09, blocked);
}

// Parallax occlusion mapping: marches along the view ray through the height map, in units of the
// wall, until the ray is below the stones. t, b and n are the tangent frame of the wall; u runs along t.
Relief caveRelief(vec2 uv, vec3 t, vec3 b, vec3 n, vec3 v, float dist)
{
    // The unmoved uv is smooth over the wall, so its derivatives have none of the jumps that
    // the marched one has at the edge of every stone. They choose the mipmap for all lookups.
    vec2 texels = vec2(textureSize(uCaveRelief, 0)) / uCaveTile;
    vec2 dx = dFdx(uv) * texels;
    vec2 dy = dFdy(uv) * texels;
    float lod = 0.5 * log2(max(min(dot(dx, dx), dot(dy, dy)), 1e-8)); // the finer axis: walls are seen at flat angles
    lod = max(lod, 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-8)) - 3.0);
    lod = max(lod, 0.0);

    vec3 view = vec3(dot(v, t), dot(v, b), dot(v, n));
    float near = uParallax ? 1.0 - smoothstep(45.0, 80.0, dist) : 0.0;
    float depth = uCaveDepth * near;
    float height = 1.0;
    if (depth > 0.0) {
        // Shift of uv from the surface down to the deepest crack, limited where the view grazes the wall.
        vec2 run = -view.xy * min(depth / max(view.z, 0.02), 2.4 / max(length(view.xy), 0.001));
        int steps = int(mix(10.0, 44.0, clamp(length(run) / 2.4, 0.0, 1.0)) * mix(0.4, 1.0, near) * (0.4 + 0.3 * float(uShading)));
        float layer = 1.0 / float(steps);
        float ray = 1.0;
        float below = caveHeight(uv, lod) - ray; // positive once the ray is inside a stone
        float before = below;
        int i = 0;
        for (; i < steps && below < 0.0; ++i) {
            before = below;
            ray -= layer;
            below = caveHeight(uv + run * (1.0 - ray), lod) - ray;
        }
        if (i > 0) {
            // The steep side of a stone rises within one layer; halving the layer keeps its edge from showing the steps.
            float free = ray + layer;
            for (int k = 0; k < 4; ++k) {
                float middle = 0.5 * (ray + free);
                float inside = caveHeight(uv + run * (1.0 - middle), lod) - middle;
                if (inside < 0.0) {
                    free = middle;
                    before = inside;
                } else {
                    ray = middle;
                    below = inside;
                }
            }
            ray += (free - ray) * below / max(below - before, 1e-4); // where the two straight lines meet
        }
        uv += run * (1.0 - ray);
        height = ray;
    } else {
        height = caveHeight(uv, lod);
    }

    Relief r;
    vec3 bump = textureLod(uCaveRelief, uv / uCaveTile, lod).xyz * 2.0 - 1.0;
    bump = mix(vec3(0.0, 0.0, 1.0), bump, uRockRelief);
    r.normal = normalize(bump.x * t + bump.y * b + bump.z * n);

    // The height of a stone also gives its tone, so every stone has one of its own. Three clear steps:
    // the face, the darker sides that only parallax can show, and an inky crack.
    vec3 stone = mix(vec3(0.190, 0.095, 0.150), vec3(0.400, 0.235, 0.225), smoothstep(0.50, 0.92, height));
    stone *= mix(0.45, 1.0, smoothstep(0.55, 0.74, bump.z));
    r.albedo = mix(vec3(0.045, 0.016, 0.070), stone, smoothstep(0.17, 0.26, height));

    r.sun = r.headlight = 1.0;
    if (depth > 0.0) {
        vec3 toLamp = normalize(uHeadlightPosition - vWorldPosition);
        r.sun = reliefLight(uv, height, vec3(dot(uSunDirection, t), dot(uSunDirection, b), dot(uSunDirection, n)), depth, lod);
        r.headlight = reliefLight(uv, height, vec3(dot(toLamp, t), dot(toLamp, b), dot(toLamp, n)), depth, lod);
    }
    return r;
}

vec3 metalHighlight(vec3 n, vec3 v, float shadow)
{
    // A studio-like environment: one broad and one narrow light strip above the horizon.
    float up = reflect(-v, n).y;
    float strips = 0.22 * smoothstep(0.30, 0.33, up) * (1.0 - smoothstep(0.52, 0.55, up))
                 + 0.12 * smoothstep(0.62, 0.65, up) * (1.0 - smoothstep(0.70, 0.73, up));
    float facing = max(dot(n, normalize(v + uSunDirection)), 0.0);
    float sun = 0.25 * smoothstep(0.90, 0.91, facing) + 0.9 * smoothstep(0.975, 0.98, facing);
    return vec3(strips + sun * shadow);
}

// Wet, sticky ink: a hard spot of sky light, a broad band below it and a glow along the outline.
vec3 inkGloss(vec3 n, vec3 v, float shadow)
{
    vec3 r = reflect(-v, n);
    float spot = dot(r, normalize(vec3(0.0, 1.0, 0.0) + 0.55 * v + 0.35 * uSunDirection));
    vec3 color = vec3(0.10, 0.030, 0.17) * smoothstep(0.30, 0.34, spot) + vec3(1.05, 0.86, 0.80) * smoothstep(0.955, 0.97, spot);
    float sun = max(dot(n, normalize(v + uSunDirection)), 0.0);
    color += vec3(1.0, 0.62, 0.36) * smoothstep(0.965, 0.975, sun) * shadow;
    float rim = rimOf(n, v);
    color += mix(vec3(0.42, 0.07, 0.30), vec3(1.0, 0.36, 0.16), shadow) * smoothstep(0.38, 0.44, rim) * smoothstep(-0.6, 0.0, n.y + 0.3) * 0.55;
    // Under dark clouds it glows all around, or nobody would see it fly.
    float dark = max(0.5 * uMood.x, uMood.y);
    return color + vec3(1.35, 0.20, 0.75) * dark * smoothstep(0.055, 0.075, rim);
}

// The lamp is a projector: in the middle of its spot stands the sign of a steam engine. A picture on
// sunlit ground only looks like dirt, so the sign fades with the sunlight (0 to 1) that reaches the
// surface. The spot itself is one flat tone, a little brighter than the sun, in light and shade alike.
vec3 applyHeadlight(vec3 color, vec3 albedo, vec3 n, float sunlight, float reach)
{
    if (uHeadlightColor == vec3(0.0))
        return color;
    vec4 p = uHeadlightMatrix * vec4(vWorldPosition, 1.0);
    vec2 at = p.xy / max(p.w, 0.001); // the spot is the unit disc
    float radius = length(at);
    float outline = texture(uHeadlightCookie, (at - vec2(0.0, SIGN_HEIGHT)) / SIGN_SIZE * 0.5 + 0.5).r;
    float w = max(0.7 * fwidth(outline), 1e-3);
    float edge = max(0.7 * fwidth(radius), 1e-3);
    if (p.w <= 0.0 || radius > 1.0)
        return color;

    float lit = 1.0 - 0.35 * smoothstep(0.98 - edge, 0.98 + edge, radius) - 0.65 * smoothstep(0.88 - edge, 0.88 + edge, radius);
    lit *= mix(smoothstep(0.5 - w, 0.5 + w, outline), 1.0, sunlight);
    vec3 toLight = uHeadlightPosition - vWorldPosition;
    float distanceToLight = length(toLight);
    lit *= 1.0 - smoothstep(0.3, 1.0, distanceToLight / uHeadlightRange);
    lit *= smoothstep(0.0, 0.12, dot(n, toLight / distanceToLight));
    // Outside the map means closer than its near plane, where there is only the locomotive.
    vec4 s = uHeadlightShadowMatrix * vec4(vWorldPosition + 0.08 * n, 1.0);
    if (uUseShadow && s.w > 0.0 && insideMap(s.xyz / s.w))
        lit *= shadowTaps(uHeadlightShadow, s.xyz / s.w);
    return mix(color, max(color, albedo * uHeadlightColor), lit * reach);
}

// The web of light that the waves cast on everything below the surface.
vec3 applyCaustics(vec3 color, vec3 albedo, vec3 n, float shadow)
{
    // The map stores light by the place where it entered the water: go back up along the ray.
    // That also draws the lines over the sides of rocks and supports. The index of water is fixed here:
    // another one on the slider moves the web as a whole.
    vec3 ray = refract(-uSunDirection, vec3(0.0, 1.0, 0.0), 1.0 / 1.33);
    vec2 entry = vWorldPosition.xz - ray.xz * (vWorldPosition.y / ray.y);
    vec2 offset = (entry - uCausticsArea.xy) / uCausticsArea.z;
    vec2 uv = offset * 0.5 + 0.5;
    float light = texture(uCaustics, uv).r; // 1 = as under a flat surface
    float around = textureLod(uCaustics, uv, log2(float(textureSize(uCaustics, 0).x) / uCausticsArea.z)).r; // mean over 2 units

    float depth = -vWorldPosition.y;
    float reach = smoothstep(0.1, 0.6, depth) * exp(-0.05 * depth);
    reach *= 1.0 - smoothstep(0.80, 0.97, max(abs(offset.x), abs(offset.y)));
    reach *= smoothstep(0.05, 0.30, dot(n, -ray)) * mix(0.12, 1.0, shadow);

    if (uStyle == STYLE_REALISTIC)
        return color * mix(1.0, clamp(0.55 + 0.75 * light, 0.0, 3.0), reach);

    float aa = clamp(fwidth(light), 0.05, 1.0);
    float glow = smoothstep(1.15 - 0.5 * aa, 1.15 + 0.5 * aa, light);
    // Only where rays really meet: the broad bright patches of a long swell stay in the glow.
    float edge = max(1.45, 1.35 * around);
    float line = smoothstep(edge - 0.5 * aa, edge + 0.5 * aa, light);
    // The light of the lines is missing between them. Flat tones instead of dots keep the web readable.
    color = mix(color, albedo * vec3(0.78, 0.50, 0.55) * sunlight(), 0.75 * reach);
    color = mix(color, (albedo * vec3(1.20, 0.80, 0.62) + vec3(0.22, 0.10, 0.07)) * sunlight(), 0.8 * reach * glow);
    return mix(color, vec3(2.1, 1.75, 1.05) * sunlight() * sunlight(), reach * line);
}

// Parts marked by kit::glowing() shine when it gets dark: windows in warm light, lamps in their own
// colour. The alpha of an instance dims its lamps.
vec3 eveningGlow(vec3 color, vec3 albedo)
{
    float lit = vUv.x < -500.0 ? smoothstep(0.3, 0.8, uMood.x) * vColor.a : 0.0;
    return mix(color, vUv.x < -1500.0 ? 2.4 * albedo : vec3(1.45, 0.85, 0.30), lit);
}

// Bombs and pools of ink shine by themselves in the dark, or nobody would see them fly.
vec3 realInk(vec3 n, vec3 v)
{
    float dark = max(0.5 * uMood.x, uMood.y);
    return dark * vec3(0.75, 0.14, 0.95) * (0.10 + smoothstep(0.02, 0.5, rimOf(n, v)));
}

// What the realistic style knows about each material. Noise breaks up the even colours of the models.
vec3 realSurface(vec3 albedo, vec3 n, vec3 v, float shadow, vec3 local)
{
    bool metal = uMaterial == MATERIAL_METAL || uMaterial == MATERIAL_RAIL;
    float grey = dot(albedo, vec3(0.3, 0.6, 0.1));
    if (uMaterial == MATERIAL_TERRAIN || uMaterial == MATERIAL_ROCK) {
        vec3 weights = triplanarWeights(local);
        float grain = 0.6 * triplanarNoise(2.3 * vLocalPosition, weights) + 0.4 * triplanarNoise(9.0 * vLocalPosition, weights);
        return realShade(mix(vec3(grey), albedo, 0.72) * mix(0.55, 1.25, grain), n, v, uSunDirection, shadow, 0.92, 0.0);
    }
    float grain = valueNoise(6.0 * vLocalPosition.xz + 4.0 * vLocalPosition.y);
    float roughness = metal ? 0.32 : uMaterial == MATERIAL_INK ? 0.12 : uMaterial == MATERIAL_CAVE ? 0.92 : uCreature ? 0.30 : 0.55;
    roughness = clamp(roughness + 0.18 * (grain - 0.5), 0.08, 1.0);
    return realShade(mix(vec3(grey), albedo, 0.85) * mix(0.88, 1.05, grain), n, v, uSunDirection, shadow, roughness, metal ? 0.85 : 0.0);
}

void main()
{
    vec4 picture = vec4(1.0);
    if (uMaterial == MATERIAL_STICKER) {
        picture = texture(uPicture, vUv);
        if (picture.a < 0.5)
            discard;
    }
    float margin = 1.0;
    if (uDissolve > 0.0) {
        margin = dissolveMargin(vLocalPosition, uDissolve);
        if (margin < 0.0)
            discard;
    }
    float opening = aimOpening(uAim, vWorldPosition - uEye);
    if (halftone(gl_FragCoord.xy, 8.0, opening) > 0.5)
        discard;

    vec3 local = normalize(vLocalNormal) * (gl_FrontFacing ? vFacing : -vFacing);
    vec3 surfaceNormal = normalize(vLocalToWorld * local);
    vec3 n = surfaceNormal;
    vec3 v = uOrtho ? uViewBack : normalize(uEye - vWorldPosition);
    vec3 albedo = vColor.rgb * pow(picture.rgb, vec3(2.2));
    vec3 color;
    float daylight = 1.0;       // less inside a tunnel
    float headlightReach = 1.0;

    if (uMaterial == MATERIAL_EMISSIVE || uMaterial == MATERIAL_MARKER) {
        color = albedo;
    } else {
        if (uMaterial == MATERIAL_TERRAIN) {
            albedo = terrainAlbedo(albedo, vLocalPosition, surfaceNormal, vWorldPosition.y);
        } else if (uMaterial == MATERIAL_ROCK) {
            n = normalize(vLocalToWorld * rockNormal(vLocalPosition, local));
            albedo *= mix(0.85, 1.08, smoothstep(0.42, 0.50, triplanarNoise(vLocalPosition * 0.35, triplanarWeights(local))));
        }
        float shadow = sunVisibility(surfaceNormal);
        if (uMaterial == MATERIAL_CAVE) {
            // The vertex colour is the direction along the wall, longer where daylight gets in.
            vec3 along = normalize(albedo - dot(albedo, surfaceNormal) * surfaceNormal);
            daylight = mix(0.30, 1.0, clamp(length(albedo) - 1.0, 0.0, 1.0));
            Relief relief = caveRelief(vUv, along, cross(surfaceNormal, along), surfaceNormal, v, distance(uEye, vWorldPosition));
            n = relief.normal;
            albedo = relief.albedo;
            shadow *= relief.sun;
            headlightReach = relief.headlight;
        }
        bool real = uStyle == STYLE_REALISTIC;
        color = real ? realSurface(albedo, n, v, shadow, local) : styleShade(albedo, n, v, uSunDirection, shadow, gl_FragCoord.xy);
        if (uCreature && !real) {
            // Many of them are as violet as the sea after sunset: light along their edges sets them apart from it.
            // Not on flat tops, which a low camera sees at the same angle as an edge, and never wider than a
            // few pixels: an arm that points at the camera is seen at this angle on half of its skin.
            float facing = dot(n, v);
            float pixels = facing / max(fwidth(facing), 1e-5) / uPixelScale; // to the edge, about twice as many
            float edge = step(0.14, rimOf(n, v)) * (1.0 - smoothstep(9.0, 13.0, pixels));
            edge *= smoothstep(-0.45, -0.25, n.y) * (1.0 - smoothstep(0.45, 0.65, n.y));
            color += edge * (1.0 - uMood.z) * byMood(vec3(0.0), vec3(0.46, 0.22, 0.40), vec3(0.32, 0.20, 0.52));
        }
        if (!real && (uMaterial == MATERIAL_METAL || uMaterial == MATERIAL_RAIL))
            color += metalHighlight(n, v, shadow) * mix(vec3(1.0), albedo, 0.4) * sunlight();
        if (uCreature && real) // the same help for the eye as a soft shimmer
            color += smoothstep(0.02, 0.5, rimOf(n, v)) * byMood(vec3(0.0), vec3(0.30, 0.17, 0.32), vec3(0.07, 0.08, 0.11));
        // Far away the ink lines on both sides of a rail almost meet. What they leave open would be a row of sparks.
        if (!real && uMaterial == MATERIAL_RAIL && !uOrtho)
            color = mix(color, SHADE_INK, 0.85 * smoothstep(90.0, 180.0, distance(uEye, vWorldPosition) / uPixelScale));
        if (uMaterial == MATERIAL_INK)
            color += real ? realInk(n, v) : inkGloss(n, v, shadow);
        if (uUseCaustics && vWorldPosition.y < 0.0)
            color = applyCaustics(color, albedo, n, shadow);
        float sunlight = shadow * smoothstep(0.0, 0.3, dot(n, uSunDirection)) * (1.0 - max(uMood.x, uMood.y));
        color = applyHeadlight(color * daylight, albedo, n, sunlight, headlightReach);
    }
    if (uMaterial != MATERIAL_EMISSIVE) {
        float beam = uMaterial == MATERIAL_CAVE ? smoothstep(0.6, 1.0, daylight) : 1.0; // it does not shine through the hill
        color = eveningGlow(color + BEAM_LIGHT * (0.2 + 2.0 * albedo) * beam * beamLight(vWorldPosition, n), albedo);
    }

    float outlined = vColor.a; // 0 for glowing signs, which are thinner than two ink lines in the distance
    if (uDissolve > 0.0) {
        outlined = smoothstep(0.10, 0.16, margin); // ink would hide the glowing rim
        float edge = 1.0 - smoothstep(0.05, 0.10, margin);
        color = mix(color, uDissolveGlow * (margin < 0.035 ? 1.0 : 0.45), edge * min(uDissolve * 20.0, 1.0));
    }

    if (opening > 0.0 || uMaterial == MATERIAL_MARKER)
        outlined = 0.0; // or every dot would get its own ink line

    if (!uOrtho) {
        vec3 toSurface = -v;
        vec3 horizon = skyBands(normalize(vec3(toSurface.x, 0.02, toSurface.z)), uSunDirection);
        color = styleFog(color, horizon, distance(uEye, vWorldPosition));
    }
    oColor = vec4(color, 1.0);
    oNormal = vec4(surfaceNormal * 0.5 + 0.5, outlined);
}
