// Shared by the scene and shadow passes so that both cut the same holes.

float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

float valueNoise3(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec2 e = vec2(0.0, 1.0);
    float bottom = mix(mix(hash13(i), hash13(i + e.yxx), f.x), mix(hash13(i + e.xyx), hash13(i + e.yyx), f.x), f.y);
    float top = mix(mix(hash13(i + e.xxy), hash13(i + e.yxy), f.x), mix(hash13(i + e.xyy), hash13(i + e.yyy), f.x), f.y);
    return mix(bottom, top, f.z);
}

// How far a point is from being dissolved; it is gone when negative.
float dissolveMargin(vec3 localPosition, float amount)
{
    float n = 0.65 * valueNoise3(localPosition * 0.4) + 0.35 * valueNoise3(localPosition * 1.4 + 17.0);
    // The noise clusters around 0.5; spread it so that the amount matches the missing area.
    return smoothstep(0.1, 0.9, n) * 0.999 - amount;
}
