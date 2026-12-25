#include "common.glsl"
#include "sky.glsl"
#include "style.glsl"
#include "scene.glsl"

const int MATERIAL_PLAIN = 0;
const int MATERIAL_TERRAIN = 1;
const int MATERIAL_ROCK = 2;
const int MATERIAL_METAL = 3;
const int MATERIAL_EMISSIVE = 4;

in vec3 vWorldPosition;
in vec3 vLocalPosition;
in vec3 vLocalNormal;
in vec4 vColor;
flat in mat3 vLocalToWorld;
flat in float vFacing;

layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormal;

uniform int uMaterial;
uniform vec3 uEye;
uniform vec3 uViewBack;   // from the scene towards the viewer
uniform bool uOrtho;
uniform vec3 uSunDirection;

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

uniform mat4 uHeadlightMatrix;
uniform vec3 uHeadlightPosition;
uniform vec3 uHeadlightColor;  // times intensity; zero = off
uniform float uHeadlightRange;
uniform sampler2D uHeadlightCookie;
uniform mat4 uHeadlightShadowMatrix; // may be a few frames old
uniform sampler2DShadow uHeadlightShadow;

uniform float uDissolve;
uniform vec3 uDissolveGlow;

bool insideMap(vec3 ndc) { return all(lessThan(abs(ndc), vec3(1.0))); }

// Share of the light that gets past the casters in a shadow map, at normalised device coordinates.
float shadowTaps(sampler2DShadow map, vec3 ndc)
{
    vec3 p = ndc * 0.5 + 0.5;
    float texel = 1.0 / float(textureSize(map, 0).x);
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += textureLod(map, vec3(p.xy + vec2(x, y) * texel, p.z), 0.0);
    return sum / 9.0;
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
        vec3 far = (uLightMatrix * vec4(vWorldPosition + offset * uShadowTexelWorld, 1.0)).xyz;
        light = insideMap(far) ? shadowTaps(uShadowMap, far) : 1.0;
    }
    return fine > 0.0 ? mix(light, shadowTaps(uNearShadowMap, near), fine) : light;
}

vec3 triplanarWeights(vec3 n)
{
    vec3 w = pow(abs(n), vec3(4.0));
    return w / (w.x + w.y + w.z);
}

float triplanarNoise(vec3 p, vec3 w)
{
    return w.x * fbm(p.zy) + w.y * fbm(p.xz) + w.z * fbm(p.xy);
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
    const float strength = 1.0;
    vec3 w = triplanarWeights(n);
    vec2 dx = texture(uRockNormal, p.zy * scale).xy * 2.0 - 1.0;
    vec2 dy = texture(uRockNormal, p.xz * scale + 0.37).xy * 2.0 - 1.0;
    vec2 dz = texture(uRockNormal, p.xy * scale + 0.71).xy * 2.0 - 1.0;
    vec3 bump = w.x * vec3(0.0, dx.y, dx.x) + w.y * vec3(dy.x, 0.0, dy.y) + w.z * vec3(dz.x, dz.y, 0.0);
    return normalize(n + strength * bump);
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

vec3 headlight(vec3 albedo, vec3 n)
{
    if (uHeadlightColor == vec3(0.0))
        return vec3(0.0);
    vec4 p = uHeadlightMatrix * vec4(vWorldPosition, 1.0);
    if (p.w <= 0.0)
        return vec3(0.0);
    vec2 uv = p.xy / p.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return vec3(0.0);
    vec3 toLight = uHeadlightPosition - vWorldPosition;
    float distanceToLight = length(toLight);
    float falloff = 1.0 - smoothstep(0.3, 1.0, distanceToLight / uHeadlightRange);
    float facing = smoothstep(0.0, 0.12, dot(n, toLight / distanceToLight));
    // Outside the map means closer than its near plane, where there is only the locomotive.
    vec4 s = uHeadlightShadowMatrix * vec4(vWorldPosition + 0.08 * n, 1.0);
    float visible = uUseShadow && s.w > 0.0 && insideMap(s.xyz / s.w) ? shadowTaps(uHeadlightShadow, s.xyz / s.w) : 1.0;
    return albedo * uHeadlightColor * texture(uHeadlightCookie, uv).r * falloff * facing * visible;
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

    float aa = clamp(fwidth(light), 0.05, 1.0);
    float glow = smoothstep(1.15 - 0.5 * aa, 1.15 + 0.5 * aa, light);
    // Only where rays really meet: the broad bright patches of a long swell stay in the glow.
    float edge = max(1.45, 1.35 * around);
    float line = smoothstep(edge - 0.5 * aa, edge + 0.5 * aa, light);
    // The light of the lines is missing between them. Flat tones instead of dots keep the web readable.
    color = mix(color, albedo * vec3(0.78, 0.50, 0.55), 0.75 * reach);
    color = mix(color, albedo * vec3(1.20, 0.80, 0.62) + vec3(0.22, 0.10, 0.07), 0.8 * reach * glow);
    return mix(color, vec3(2.1, 1.75, 1.05), reach * line);
}

void main()
{
    float margin = 1.0;
    if (uDissolve > 0.0) {
        margin = dissolveMargin(vLocalPosition, uDissolve);
        if (margin < 0.0)
            discard;
    }

    vec3 local = normalize(vLocalNormal) * (gl_FrontFacing ? vFacing : -vFacing);
    vec3 surfaceNormal = normalize(vLocalToWorld * local);
    vec3 n = surfaceNormal;
    vec3 v = uOrtho ? uViewBack : normalize(uEye - vWorldPosition);
    vec3 albedo = vColor.rgb;
    vec3 color;

    if (uMaterial == MATERIAL_EMISSIVE) {
        color = albedo;
    } else {
        if (uMaterial == MATERIAL_TERRAIN) {
            albedo = terrainAlbedo(albedo, vLocalPosition, surfaceNormal, vWorldPosition.y);
        } else if (uMaterial == MATERIAL_ROCK) {
            n = normalize(vLocalToWorld * rockNormal(vLocalPosition, local));
            albedo *= mix(0.85, 1.08, smoothstep(0.42, 0.50, triplanarNoise(vLocalPosition * 0.35, triplanarWeights(local))));
        }
        float shadow = sunVisibility(surfaceNormal);
        color = styleShade(albedo, n, v, uSunDirection, shadow, gl_FragCoord.xy);
        if (uMaterial == MATERIAL_METAL)
            color += metalHighlight(n, v, shadow) * mix(vec3(1.0), albedo, 0.4);
        if (uUseCaustics && vWorldPosition.y < 0.0)
            color = applyCaustics(color, albedo, n, shadow);
        color += headlight(albedo, n);
    }

    float outlined = 1.0;
    if (uDissolve > 0.0) {
        outlined = smoothstep(0.10, 0.16, margin); // ink would hide the glowing rim
        float edge = 1.0 - smoothstep(0.05, 0.10, margin);
        color = mix(color, uDissolveGlow * (margin < 0.035 ? 1.0 : 0.45), edge * min(uDissolve * 20.0, 1.0));
    }

    if (!uOrtho) {
        vec3 toSurface = -v;
        vec3 horizon = skyBands(normalize(vec3(toSurface.x, 0.02, toSurface.z)), uSunDirection);
        color = styleFog(color, horizon, distance(uEye, vWorldPosition));
    }
    oColor = vec4(color, 1.0);
    oNormal = vec4(surfaceNormal * 0.5 + 0.5, outlined);
}
