// Sky colour (linear RGB) for a unit direction. Replaced once the art style is chosen.
vec3 skyColor(vec3 dir, vec3 sunDir)
{
    vec3 color = mix(vec3(1.0, 0.45, 0.20), vec3(0.18, 0.10, 0.32), smoothstep(0.0, 0.5, dir.y));
    return mix(color, vec3(1.0, 0.85, 0.50), step(0.995, dot(dir, sunDir)));
}
