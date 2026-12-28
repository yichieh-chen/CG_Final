// The realistic style: light as it is measured instead of flat tones. Needs common.glsl and byMood().

// How much light the haze scatters forwards, for the cosine c of the angle to the sun.
float henyeyGreenstein(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * c, 1.5)); }

// The clear sky, without the disc of the sun.
vec3 realSky(vec3 dir, vec3 sunDir)
{
    float up = max(dir.y, 0.0);
    float side = 0.5 + 0.5 * dot(normalize(dir.xz + 1e-5), normalize(sunDir.xz));
    vec3 low = byMood(mix(vec3(0.46, 0.36, 0.42), vec3(1.10, 0.55, 0.26), side * side),
                      mix(vec3(0.12, 0.12, 0.21), vec3(0.75, 0.26, 0.10), side * side),
                      mix(vec3(0.19, 0.215, 0.24), vec3(0.31, 0.29, 0.27), side));
    vec3 middle = byMood(mix(vec3(0.24, 0.30, 0.46), vec3(0.62, 0.47, 0.40), side), mix(vec3(0.06, 0.08, 0.18), vec3(0.20, 0.13, 0.19), side), vec3(0.125, 0.145, 0.17));
    vec3 high = byMood(vec3(0.075, 0.145, 0.33), vec3(0.018, 0.030, 0.095), vec3(0.060, 0.074, 0.094));
    vec3 color = mix(mix(low, middle, smoothstep(0.0, 0.22, up)), high, smoothstep(0.10, 0.85, up));
    vec3 sun = normalize(vec3(sunDir.x, mix(sunDir.y, -0.10, uMood.x), sunDir.z));
    return color + (1.0 - uMood.y) * vec3(1.0, 0.55, 0.25) * 0.35 * henyeyGreenstein(dot(dir, sun), 0.80);
}

vec3 realSunlight() { return byMood(vec3(4.3, 2.55, 1.35), vec3(0.55, 0.27, 0.18), vec3(0.20, 0.22, 0.25)); }

// Cook-Torrance highlight without the Fresnel term, times the cosine of the light: how many of the tiny
// mirrors of a rough surface show the light to the eye.
float microfacets(vec3 n, vec3 v, vec3 l, float roughness)
{
    float a = roughness * roughness;
    float nh = max(dot(n, normalize(v + l)), 0.0);
    float nv = max(dot(n, v), 0.02);
    float nl = max(dot(n, l), 0.0);
    float q = nh * nh * (a * a - 1.0) + 1.0;
    float distribution = a * a / (PI * q * q);
    float k = 0.5 * a;
    float shadowing = 1.0 / (4.0 * (nv * (1.0 - k) + k) * (nl * (1.0 - k) + k));
    return distribution * shadowing * nl;
}

// n, v, l are unit vectors from the surface. metal: 1 = all light is mirrored, in the colour of the surface.
vec3 realShade(vec3 albedo, vec3 n, vec3 v, vec3 l, float shadow, float roughness, float metal)
{
    vec3 mirrored = mix(vec3(0.04), albedo, metal); // straight on
    float nv = clamp(dot(n, v), 0.02, 1.0);
    vec3 grazing = mirrored + (max(vec3(1.0 - roughness), mirrored) - mirrored) * pow(1.0 - nv, 5.0);

    vec3 ground = byMood(vec3(0.14, 0.12, 0.12), vec3(0.04, 0.04, 0.065), vec3(0.075, 0.090, 0.098));
    vec3 sky = realSky(normalize(vec3(n.x, abs(n.y) + 0.6, n.z)), l);
    vec3 ambient = byMood(1.0, 1.5, 1.7) * mix(ground, sky, 0.5 + 0.5 * n.y);
    vec3 r = reflect(-v, n);
    vec3 around = mix(realSky(normalize(vec3(r.x, max(r.y, 0.02), r.z)), l), ambient, roughness);
    around = mix(ground, around, smoothstep(-0.25, 0.15, r.y));

    vec3 sunMirrored = mirrored + (1.0 - mirrored) * pow(1.0 - max(dot(v, normalize(v + l)), 0.0), 5.0);
    float sun = max(dot(n, l), 0.0) * shadow;
    vec3 color = albedo * (1.0 - metal) * (0.50 * sun * realSunlight() + 1.15 * ambient);
    color += 0.6 * shadow * sunMirrored * microfacets(n, v, l, max(roughness, 0.12)) * realSunlight();
    color += grazing * around;
    return color * (1.0 + 1.2 * uMood.z);
}

// Soft clouds that hide the sky and its sun; far away they sink into the haze.
vec3 realClouds(vec3 color, vec3 dir, vec3 sun, float time)
{
    vec2 p = vec2(0.53, 0.85) * dir.xz / (max(dir.y, 0.0) + 0.13) + 4.0 + 0.012 * time;
    vec2 towards = 0.22 * normalize(sun.xz);
    float here = fbm(p) + 0.32 * fbm(4.1 * p) - 0.16;
    float there = fbm(p + towards) + 0.32 * fbm(4.1 * (p + towards)) - 0.16;
    float cover = mix(smoothstep(0.46, 0.72, here), smoothstep(0.10, 0.45, here), uMood.y);
    float light = clamp(0.55 + 2.4 * (here - there), 0.0, 1.0); // thinner towards the sun: its light gets in
    vec3 dark = byMood(vec3(0.30, 0.25, 0.31), vec3(0.06, 0.06, 0.12), vec3(0.060, 0.070, 0.084));
    vec3 bright = byMood(vec3(1.25, 0.72, 0.46), vec3(0.55, 0.20, 0.16), vec3(0.210, 0.230, 0.255));
    vec3 cloud = mix(dark, bright, light);
    cloud += (1.0 - uMood.y) * (1.0 - cover) * pow(max(dot(dir, sun), 0.0), 5.0) * vec3(0.7, 0.35, 0.12);
    return mix(color, cloud, cover * smoothstep(0.015, 0.16, dir.y) * mix(0.85, 0.95, uMood.y));
}
