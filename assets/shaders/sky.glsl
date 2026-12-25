// Dusk sky in flat bands (linear RGB) for a unit direction. Needs common.glsl.
// All edges are one pixel wide, so call these functions outside of branches that differ per pixel.
const vec3 SUN_COLOR = vec3(1.9, 1.45, 0.62);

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

vec3 skyColor(vec3 dir, vec3 sunDir)
{
    float azimuth = atan(dir.x, dir.z);
    float sunSide = towardsSun(dir, sunDir);
    vec3 color = skyBands(dir, sunDir);

    // Long flat clouds.
    float mask = smoothstep(0.03, 0.10, dir.y) * (1.0 - smoothstep(0.45, 0.75, dir.y));
    float seam = abs(azimuth) / PI; // blend the wrap-around away
    vec2 p = vec2(azimuth * 2.6, dir.y * 11.0);
    float cloud = mix(fbm(p + 20.0), fbm(vec2(abs(azimuth) * 2.6, dir.y * 11.0) + 60.0), smoothstep(0.75, 0.95, seam));
    float density = cloud * mix(0.8, 1.0, mask) * smoothstep(0.0, 0.03, mask);
    float body = skyStep(0.52, density);
    float lining = body - skyStep(0.56, density);
    color = mix(color, mix(vec3(0.30, 0.05, 0.17), vec3(0.75, 0.13, 0.15), sunSide), 0.75 * body);
    color = mix(color, vec3(1.0, 0.48, 0.22), 0.8 * lining * sunSide);

    float facing = dot(dir, sunDir);
    color = mix(color, vec3(1.0, 0.55, 0.22), 0.55 * skyStep(0.972, facing));
    return mix(color, SUN_COLOR, skyStep(0.985, facing));
}
