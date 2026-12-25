// The look of every lit surface. Replaced once the art style is chosen, so
// other shaders must go through these functions and not hard-code colours.

const vec3 WATER_DEEP = vec3(0.02, 0.24, 0.34);
const vec3 WATER_SHALLOW = vec3(0.10, 0.55, 0.60);
const vec3 FOAM_COLOR = vec3(0.95, 0.97, 0.94);

// n, v, l are unit vectors from the surface; shadow is 0 (in shadow) to 1.
vec3 styleShade(vec3 albedo, vec3 n, vec3 v, vec3 l, float shadow, vec2 fragCoord)
{
    float light = max(dot(n, l), 0.0) * shadow;
    float band = light > 0.45 ? 1.0 : light > 0.05 ? 0.8 : 0.55;
    return albedo * band;
}

vec3 styleFog(vec3 color, vec3 skyAtHorizon, float distanceToEye)
{
    return mix(color, skyAtHorizon, smoothstep(250.0, 800.0, distanceToEye) * 0.8);
}
