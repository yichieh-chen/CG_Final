// Dusk sky in flat bands (linear RGB) for a unit direction. Needs common.glsl.
const vec3 SUN_COLOR = vec3(1.9, 1.45, 0.62);

vec3 skyColor(vec3 dir, vec3 sunDir)
{
    float azimuth = atan(dir.x, dir.z);
    float towardsSun = 0.5 + 0.5 * dot(normalize(dir.xz + 1e-5), normalize(sunDir.xz));
    float h = max(dir.y, 0.0);

    // Hand-cut bands: the edge of each one waves a little.
    float level = (h * 2.0 + 0.025 * sin(azimuth * 5.0) + 0.012 * sin(azimuth * 13.0 + 2.0)) * 6.0 - 1.1 * towardsSun;
    float band = clamp(floor(level + 1.0) / 6.0, 0.0, 1.0);
    vec3 warm = mix(vec3(0.62, 0.10, 0.16), vec3(1.00, 0.34, 0.09), towardsSun);
    vec3 color = band < 0.34 ? mix(warm, vec3(0.62, 0.10, 0.20), band / 0.34)
                             : mix(vec3(0.62, 0.10, 0.20), vec3(0.085, 0.022, 0.180), (band - 0.34) / 0.66);

    // Long flat clouds. Fog asks for the colour at the horizon, below them, for every pixel: skip the noise there.
    float mask = smoothstep(0.03, 0.10, dir.y) * (1.0 - smoothstep(0.45, 0.75, dir.y));
    if (mask >= 0.02) {
        float seam = abs(azimuth) / PI; // blend the wrap-around away
        vec2 p = vec2(azimuth * 2.6, dir.y * 11.0);
        float cloud = mix(fbm(p + 20.0), fbm(vec2(abs(azimuth) * 2.6, dir.y * 11.0) + 60.0), smoothstep(0.75, 0.95, seam));
        float density = cloud * mix(0.8, 1.0, mask);
        float body = step(0.52, density);
        float lining = body - step(0.56, density);
        color = mix(color, mix(vec3(0.30, 0.05, 0.17), vec3(0.75, 0.13, 0.15), towardsSun), 0.75 * body);
        color = mix(color, vec3(1.0, 0.48, 0.22), 0.8 * lining * towardsSun);
    }

    float facing = dot(dir, sunDir);
    color = mix(color, vec3(1.0, 0.55, 0.22), 0.55 * step(0.972, facing));
    return mix(color, SUN_COLOR, step(0.985, facing));
}
