// The water surface as the sum of its three sources. A surface sample is
// vec3(height, dh/dx, dh/dz). Used by the surface itself and by the caustics.

const int WAVE_COUNT = 6; // kWaveCount in Water.cpp
uniform vec4 uWaves[WAVE_COUNT]; // direction * wavenumber, angular speed, amplitude
uniform vec2 uSwellFade;         // distances from the middle where the swell starts and ends to fade
uniform vec2 uSeaCenter;         // of the detailed sea
uniform vec2 uRippleCenter;      // of the ripples; a step behind it at most
uniform float uTime;
uniform sampler2D uHeightMap;    // current frame of the image sequence, tiling
uniform float uHeightMapStrength;
uniform sampler2D uRipples;
uniform float uRippleStrength;
uniform float uRippleHalfSize;

const float DETAIL_TILE_A = 38.0;
const float DETAIL_TILE_B = 21.0;
const mat2 DETAIL_ROTATION = mat2(0.8, 0.6, -0.6, 0.8);

// spacing is the distance between samples; waves too short for it are left out.
vec3 swellSurface(vec2 xz, float spacing)
{
    vec3 sum = vec3(0.0);
    for (int i = 0; i < WAVE_COUNT; ++i) {
        vec2 k = uWaves[i].xy;
        float phase = dot(k, xz) - uWaves[i].z * uTime;
        float samplesPerWave = 6.2831853 / (length(k) * max(spacing, 1e-4));
        float amplitude = uWaves[i].w * smoothstep(2.0, 4.0, samplesPerWave);
        sum += amplitude * vec3(sin(phase), k * cos(phase));
    }
    return sum * (1.0 - smoothstep(uSwellFade.x, uSwellFade.y, length(xz - uSeaCenter)));
}

vec2 detailUvA(vec2 xz) { return xz / DETAIL_TILE_A + uTime * vec2(0.011, 0.006); }
vec2 detailUvB(vec2 xz) { return DETAIL_ROTATION * xz / DETAIL_TILE_B - uTime * vec2(0.009, 0.016); }

vec3 combineDetail(vec3 a, vec3 b)
{
    vec3 first = vec3(a.x, a.yz / DETAIL_TILE_A);
    vec3 second = vec3(b.x, (b.yz * DETAIL_ROTATION) / DETAIL_TILE_B);
    return uHeightMapStrength * (0.65 * first + 0.35 * second);
}

vec3 detailSurfaceLod(vec2 xz, float spacing)
{
    float texels = float(textureSize(uHeightMap, 0).x) * spacing;
    return combineDetail(textureLod(uHeightMap, detailUvA(xz), max(log2(texels / DETAIL_TILE_A), 0.0)).xyz,
                         textureLod(uHeightMap, detailUvB(xz), max(log2(texels / DETAIL_TILE_B), 0.0)).xyz);
}

vec2 rippleUv(vec2 xz) { return (xz - uRippleCenter) / (2.0 * uRippleHalfSize) + 0.5; }

vec3 rippleSurfaceLod(vec2 xz, float spacing)
{
    float texels = float(textureSize(uRipples, 0).x) * spacing / (2.0 * uRippleHalfSize);
    return uRippleStrength * textureLod(uRipples, rippleUv(xz), max(log2(texels), 0.0)).xyz;
}
