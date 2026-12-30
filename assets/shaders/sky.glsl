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
    if (uStyle == STYLE_REALISTIC)
        return realSky(dir, sunDir);
    float azimuth = atan(dir.x, dir.z);
    float sunSide = towardsSun(dir, sunDir);

    // Hand-cut bands: the edge of each one waves a little. They continue below the horizon, where the sea ends early for a high camera.
    float level = (dir.y * 2.0 + 0.025 * sin(azimuth * 5.0) + 0.012 * sin(azimuth * 13.0 + 2.0)) * 6.0 - mix(1.1, 0.5, uMood.x) * sunSide;
    float w = clamp(1.5 * fwidth(level), 1e-5, 1.0);
    float cell = floor(level + 0.5 * w);
    float band = clamp((cell + min((level + 0.5 * w - cell) / w, 1.0)) / 6.0, 0.0, 1.0); // floor(level + 1) with sloping risers
    vec3 low = mix(mix(vec3(0.62, 0.10, 0.16), vec3(1.00, 0.34, 0.09), sunSide), mix(vec3(0.30, 0.040, 0.15), vec3(1.05, 0.24, 0.045), sunSide), uMood.x);
    vec3 middle = mix(vec3(0.62, 0.10, 0.20), mix(vec3(0.17, 0.025, 0.15), vec3(0.36, 0.035, 0.15), sunSide), uMood.x);
    vec3 high = mix(vec3(0.085, 0.022, 0.180), vec3(0.020, 0.009, 0.085), uMood.x);
    if (uStyle == STYLE_WOODBLOCK) { // from bare paper over the red of the evening up to blue
        low = mix(vec3(0.86, 0.66, 0.40), vec3(0.93, 0.50, 0.24), sunSide);
        middle = vec3(0.84, 0.76, 0.56);
        high = mix(vec3(0.045, 0.140, 0.270), vec3(0.020, 0.050, 0.130), uMood.x);
    }
    vec3 color = band < 0.34 ? mix(low, middle, band / 0.34) : mix(middle, high, (band - 0.34) / 0.66);
    return mix(color, stormHaze(), uMood.y);
}

// What is seen between the end of the water's grid and the horizon once the golden haze is gone:
// flat strokes of waves, and the setting sun in them. below = -dir.y > 0.
vec3 farSea(vec3 dir, vec3 sunDir)
{
    float below = max(-dir.y, 0.002);
    float azimuth = atan(dir.x, dir.z);
    float sunSide = towardsSun(dir, sunDir);
    // Strokes are as much smaller as they are further away.
    vec2 at = vec2(9.0 * azimuth, 5.0 * log(below));
    float wave = valueNoise(at * vec2(1.0, 1.6) + 0.15 * uCloudTime) * 0.6 + valueNoise(at * vec2(3.1, 4.0) - 0.10 * uCloudTime) * 0.4;
    vec3 dark = mix(mix(vec3(0.095, 0.020, 0.140), vec3(0.200, 0.030, 0.125), sunSide), 0.75 * stormHaze(), uMood.y);
    vec3 light = mix(mix(vec3(0.170, 0.030, 0.160), vec3(0.420, 0.070, 0.115), sunSide), stormHaze(), uMood.y);
    vec3 color = mix(dark, light, skyStep(0.5, wave));
    float mirrored = dot(normalize(vec3(dir.x, 0.30 * below, dir.z)), sunInSky(sunDir));
    return mix(color, vec3(1.25, 0.46, 0.13), sunIsOut() * skyStep(0.985, mirrored) * skyStep(0.42, wave));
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

// The first stars, high up and away from the sun: dots, and some with four rays.
vec3 stars(vec3 dir, vec3 sunDir)
{
    const float CELLS = 17.0;
    float up = max(dir.y, 0.0);
    vec2 p = dir.xz / (1.0 + up) * CELLS; // seen from the point below: circles stay circles
    vec2 cell = floor(p);
    float chance = hash12(cell + 3.7);
    vec2 middle = cell + 0.25 + 0.5 * vec2(hash12(cell + 11.3), hash12(cell + 27.9));
    vec2 d = abs(p - middle) * (1.0 + up) / CELLS; // radians
    float size = mix(0.0014, 0.0034, fract(chance * 7.0));
    float rays = 1.0 - smoothstep(0.7, 1.0, (sqrt(d.x) + sqrt(d.y)) / sqrt(3.2 * size));
    float disc = 1.0 - smoothstep(0.8, 1.2, length(d) / size);
    float dark = smoothstep(0.16, 0.45, dir.y + 0.10 * (1.0 - 2.0 * towardsSun(dir, sunDir)));
    return vec3(0.75, 0.62, 0.95) * max(disc, rays * step(0.6, fract(chance * 7.0))) * step(chance, 0.45 * dark);
}

// Flat clouds with a bright fringe towards the sun, dots on the far side and an ink line below them.
vec3 cloudsOver(vec3 color, vec3 dir, vec3 sunDir)
{
    vec2 at = vec2(atan(dir.x, dir.z), dir.y);
    float sunSide = towardsSun(dir, sunDir);
    float density = cloudDensity(at, 4);
    float body = skyStep(0.52, density);
    vec3 cloud = mix(mix(vec3(0.30, 0.05, 0.17), vec3(0.75, 0.13, 0.15), sunSide), mix(vec3(0.050, 0.012, 0.095), vec3(0.190, 0.022, 0.115), sunSide), uMood.x);
    vec3 fringe = mix(vec3(1.0, 0.48, 0.22), vec3(1.05, 0.25, 0.13), uMood.x);
    if (uStyle == STYLE_WOODBLOCK) {
        cloud = mix(vec3(0.50, 0.44, 0.36), vec3(0.95, 0.80, 0.58), sunSide);
        fringe = vec3(0.95, 0.88, 0.72);
    }
    if (uMood.x > 0.0)
        color += uMood.x * (1.0 - body) * stars(dir, sunDir);
    color = mix(color, cloud, 0.75 * body);
    if (!uCloudsMove)
        return mix(color, fringe, 0.8 * (body - skyStep(0.56, density)) * sunSide);

    // Slope of the broad shape in the direction of the sun: 1 = this edge faces it.
    vec2 sunwards = vec2(sunDir.x * cos(at.x) - sunDir.z * sin(at.x), sunDir.y - dir.y * dot(dir, sunDir));
    float lit = clamp(9.0 * (cloudDensity(at, 2) - cloudDensity(at + 0.06 * sunwards, 2)), -1.0, 1.0);
    float shade = (1.0 - smoothstep(-0.9, 0.1, lit)) * smoothstep(0.525, 0.56, density);
    color = mix(color, 0.45 * cloud + vec3(0.02, 0.0, 0.05), 0.75 * comicDots(gl_FragCoord.xy, 6.0, 0.6 * shade));
    color = mix(color, fringe, 0.8 * (body - skyStep(0.545 + 0.025 * lit, density)) * sunSide);
    float line = 1.0 - smoothstep(1.0, 2.0, (density - 0.52) / max(fwidth(density) * uPixelScale, 1e-6));
    return mix(color, vec3(0.10, 0.012, 0.13), 0.7 * body * line * (1.0 - smoothstep(-0.4, 0.0, lit)) * smoothstep(0.05, 0.08, dir.y));
}

// The ceiling of the storm, seen in perspective: heavy layers in three flat tones that roll over each other,
// dotted along their edges, over a slit of red light. a = how thin the clouds are, 0, 0.5 or 1.
vec4 stormClouds(vec3 dir, float sunSide)
{
    vec2 p = dir.xz / (max(dir.y, 0.0) + 0.16);
    float thick = fbm(p * 0.9 + uCloudTime * vec2(0.070, 0.021)) + 0.35 * fbm(p * 2.7 - uCloudTime * vec2(0.110, 0.0)) - 0.15;
    float middle = skyStep(0.42, thick);
    float heavy = skyStep(0.56, thick);
    vec3 color = mix(mix(vec3(0.150, 0.070, 0.235), vec3(0.080, 0.036, 0.150), middle), vec3(0.034, 0.014, 0.080), heavy);
    if (uStyle == STYLE_WOODBLOCK)
        color = mix(mix(vec3(0.30, 0.33, 0.33), vec3(0.13, 0.17, 0.21), middle), vec3(0.035, 0.060, 0.100), heavy);
    float edge = min(2.0 - smoothstep(0.0, 0.05, abs(thick - 0.42)) - smoothstep(0.0, 0.05, abs(thick - 0.56)), 1.0);
    color = mix(color, vec3(0.034, 0.014, 0.080), comicDots(gl_FragCoord.xy, 6.0, 0.35 * edge));
    float rim = middle - skyStep(0.430, thick) + heavy - skyStep(0.570, thick);
    color = mix(color, vec3(0.300, 0.120, 0.330), 0.45 * rim);
    float height = dir.y + 0.010 * sin(9.0 * dir.x) + 0.006 * sin(23.0 * dir.z);
    color = mix(mix(vec3(0.130, 0.048, 0.160), vec3(0.200, 0.060, 0.150), sunSide), color, skyStep(0.060, height));
    color = mix(mix(vec3(0.250, 0.070, 0.150), vec3(0.460, 0.090, 0.110), sunSide), color, skyStep(0.034, height));
    if (uStyle == STYLE_WOODBLOCK)
        color = mix(vec3(0.42, 0.40, 0.32), color, smoothstep(0.0, 0.18, dir.y));
    return vec4(color, 1.0 - 0.5 * middle - 0.5 * heavy);
}

// The storm comes over the sky as a front with a torn edge: 0 = not yet here, 1 = here.
float stormFront(vec3 dir)
{
    const vec2 FROM = vec2(0.958, 0.287);
    float ahead = 0.5 - 0.5 * dot(dir.xz, FROM) + 0.5 * (fbm(6.0 * dir.xz + 3.0 * dir.y) - 0.5);
    float inside = 1.5 * uMood.y - 0.25 - ahead;
    return max(skyStep(0.0, inside), comicDots(gl_FragCoord.xy, 8.0, 0.7 * smoothstep(-0.16, 0.0, inside)));
}

vec3 realSkyColor(vec3 dir, vec3 sunDir)
{
    vec3 sun = sunInSky(sunDir);
    float facing = max(dot(dir, sun), 0.0);
    vec3 color = realSky(dir, sunDir);
    color += sunIsOut() * (vec3(30.0, 19.0, 9.0) * smoothstep(0.99955, 0.99980, facing) + vec3(1.6, 0.9, 0.4) * pow(facing, 700.0));
    return realClouds(color, dir, sun, uCloudsMove ? uCloudTime : 0.0);
}

// rgb, and how thin the clouds of a storm are, which decides what lightning does there: see skyFlash().
vec4 skyColor(vec3 dir, vec3 sunDir)
{
    if (uStyle == STYLE_REALISTIC)
        return vec4(realSkyColor(dir, sunDir), 0.5);
    vec3 color = skyBands(dir, sunDir);
    vec3 sun = sunInSky(sunDir);
    if (uMood.y < 1.0) {
        color = cloudsOver(color, dir, sun);
        float facing = dot(dir, sun);
        color = mix(color, vec3(1.0, 0.55, 0.22), 0.55 * skyStep(0.972, facing));
        color = mix(color, SUN_COLOR, skyStep(0.985, facing));
    }
    vec4 sky = vec4(color, 1.0);
    if (uMood.y > 0.0) {
        vec4 storm = stormClouds(dir, towardsSun(dir, sunDir));
        sky = vec4(mix(color, storm.rgb, stormFront(dir)), storm.a);
    }
    if (uMood.x > 0.0)
        sky = mix(sky, vec4(farSea(dir, sunDir), 0.0), uMood.x * skyStep(0.0, -dir.y));
    return sky;
}
