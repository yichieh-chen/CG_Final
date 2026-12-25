#include "water_surface.glsl"

out vec2 vFlat; // where the ray lands under a flat surface

uniform int uGridCells;
uniform float uHalfSize; // of the lit floor area
uniform float uFloorDepth;
uniform float uRefractiveIndex;
uniform vec3 uSunDir;

void main()
{
    ivec2 cell = ivec2(gl_VertexID % (uGridCells + 1), gl_VertexID / (uGridCells + 1));
    float spacing = 2.0 * uHalfSize / float(uGridCells - 8);
    vFlat = (vec2(cell) - 0.5 * float(uGridCells)) * spacing;

    vec3 flatRay = refract(-uSunDir, vec3(0.0, 1.0, 0.0), 1.0 / uRefractiveIndex);
    vec2 xz = vFlat + flatRay.xz / flatRay.y * uFloorDepth; // back up along the ray

    vec3 surface = swellSurface(xz, spacing) + detailSurfaceLod(xz, spacing) + rippleSurfaceLod(xz, spacing);
    vec3 normal = normalize(vec3(-surface.y, 1.0, -surface.z));
    vec3 ray = refract(-uSunDir, normal, 1.0 / uRefractiveIndex);
    vec2 landing = xz - ray.xz / min(ray.y, -0.1) * (uFloorDepth + surface.x);

    // Even light at the rim: the texture is clamped beyond it.
    vec2 rim = abs(vFlat) / uHalfSize;
    landing = mix(landing, vFlat, smoothstep(0.85, 0.99, max(rim.x, rim.y)));
    gl_Position = vec4(landing / uHalfSize, 0.0, 1.0);
}
