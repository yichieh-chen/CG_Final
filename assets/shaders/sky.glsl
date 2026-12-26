// Dusk sky in flat bands (linear RGB) for a unit direction. Needs common.glsl.
// All edges are one pixel wide, so call these functions outside of branches that differ per pixel.
#include "style.glsl"

const vec3 SUN_COLOR = vec3(1.9, 1.45, 0.62);

uniform bool uCloudsMove; // off: the clouds of the first moment, without ink and dots
uniform float uCloudTime; // seconds that they have been drifting

// A step, softened over the pixel in which it happens.
float skyStep(float edge, float x)
{
    float w = max(0.75 * fwidth(x), 1e-5);
    return smoothstep(edge - w, edge + w, x);
}

float towardsSun(vec3 dir, vec3 sunDir)
{
    return 0.5 + 0.5 * dot(normalize(dir.xz + 1e-5), normalize(sunDir.xz));
}

// Without clouds and sun, which is all that fog at the horizon needs.
vec3 skyBands(vec3 dir, vec3 sunDir)
{
    float azimuth = atan(dir.x, dir.z);
    float sunSide = towardsSun(dir, sunDir);

    // Hand-cut bands: the edge of each one waves a little. They continue below the horizon, where the sea ends early for a high camera.
    float level = (dir.y * 2.0 + 0.025 * sin(azimuth * 5.0) + 0.012 * sin(azimuth * 13.0 + 2.0)) * 6.0 - 1.1 * sunSide;
    float w = clamp(1.5 * fwidth(level), 1e-5, 1.0);
    float cell = floor(level + 0.5 * w);
    float band = clamp((cell + min((level + 0.5 * w - cell) / w, 1.0)) / 6.0, 0.0, 1.0); // floor(level + 1) with sloping risers
    vec3 warm = mix(vec3(0.62, 0.10, 0.16), vec3(1.00, 0.34, 0.09), sunSide);
    return band < 0.34 ? mix(warm, vec3(0.62, 0.10, 0.20), band / 0.34)
                       : mix(vec3(0.62, 0.10, 0.20), vec3(0.085, 0.022, 0.180), (band - 0.34) / 0.66);
}

// Clouds that slowly change: each finer octave slides over the broader ones.
float cloudNoise(vec2 p, int octaves)
{
    const vec2 CHURN = vec2(0.045, 0.028); // cells per second
    float sum = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * valueNoise(p);
        p = p * 2.03 + 7.1 + uCloudTime * CHURN;
        amplitude *= 0.5;
    }
    return sum;
}

// Long flat clouds of the evening: how far a place is inside of one, with the outline at 0.52.
// at = azimuth and y of the direction.
float cloudDensity(vec2 at, int octaves)
{
    const float DRIFT = 0.010; // radians per second around the horizon
    const vec2 SCALE = vec2(2.6, 11.0);
    float mask = smoothstep(0.03, 0.10, at.y) * (1.0 - smoothstep(0.45, 0.75, at.y));
    float azimuth = mod(at.x + DRIFT * uCloudTime + PI, 2.0 * PI) - PI;
    vec2 p = vec2(azimuth, at.y) * SCALE + 20.0;

    // Before a full turn is over, blend into what comes next.
    vec2 next = uCloudsMove ? p - vec2(2.0 * PI * SCALE.x, 0.0) : vec2(abs(azimuth), at.y) * SCALE + 60.0;
    float seam = smoothstep(0.75, 0.95, (uCloudsMove ? azimuth : abs(azimuth)) / PI);
    float cloud = mix(cloudNoise(p, octaves), seam > 0.0 ? cloudNoise(next, octaves) : 0.0, seam);
    return cloud * mix(0.8, 1.0, mask) * smoothstep(0.0, 0.03, mask);
}

// Flat clouds with a bright fringe towards the sun, dots on the far side and an ink line below them.
vec3 cloudsOver(vec3 color, vec3 dir, vec3 sunDir)
{
    vec2 at = vec2(atan(dir.x, dir.z), dir.y);
    float sunSide = towardsSun(dir, sunDir);
    float density = cloudDensity(at, 4);
    float body = skyStep(0.52, density);
    vec3 cloud = mix(vec3(0.30, 0.05, 0.17), vec3(0.75, 0.13, 0.15), sunSide);
    vec3 fringe = vec3(1.0, 0.48, 0.22);
    color = mix(color, cloud, 0.75 * body);
    if (!uCloudsMove)
        return mix(color, fringe, 0.8 * (body - skyStep(0.56, density)) * sunSide);

    // Slope of the broad shape in the direction of the sun: 1 = this edge faces it.
    vec2 sunwards = vec2(sunDir.x * cos(at.x) - sunDir.z * sin(at.x), sunDir.y - dir.y * dot(dir, sunDir));
    float lit = clamp(9.0 * (cloudDensity(at, 2) - cloudDensity(at + 0.06 * sunwards, 2)), -1.0, 1.0);
    float shade = smoothstep(0.1, -0.9, lit) * smoothstep(0.525, 0.56, density);
    color = mix(color, 0.45 * cloud + vec3(0.02, 0.0, 0.05), 0.75 * halftone(gl_FragCoord.xy, 6.0, 0.6 * shade));
    color = mix(color, fringe, 0.8 * (body - skyStep(0.545 + 0.025 * lit, density)) * sunSide);
    float line = 1.0 - smoothstep(1.0, 2.0, (density - 0.52) / max(fwidth(density) * uPixelScale, 1e-6));
    return mix(color, vec3(0.10, 0.012, 0.13), 0.7 * body * line * smoothstep(0.0, -0.4, lit) * smoothstep(0.05, 0.08, dir.y));
}

vec3 skyColor(vec3 dir, vec3 sunDir)
{
    vec3 color = cloudsOver(skyBands(dir, sunDir), dir, sunDir);
    float facing = dot(dir, sunDir);
    color = mix(color, vec3(1.0, 0.55, 0.22), 0.55 * skyStep(0.972, facing));
    return mix(color, SUN_COLOR, skyStep(0.985, facing));
}
