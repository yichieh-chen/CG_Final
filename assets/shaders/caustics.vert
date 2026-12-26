#include "water_surface.glsl"

out vec2 vFlat; // where the ray enters the water

uniform int uGridCells;
uniform vec2 uCenter;
uniform float uHalfSize; // of the lit area
uniform float uMargin;   // of surface around it
uniform float uFocus;    // depth at which the light is caught
uniform float uDetail;   // distance between samples of the finer waves
uniform float uRefractiveIndex;
uniform vec3 uSunDir;

void main()
{
    ivec2 cell = ivec2(gl_VertexID % (uGridCells + 1), gl_VertexID / (uGridCells + 1));
    vFlat = uCenter + (vec2(cell) / float(uGridCells) * 2.0 - 1.0) * (uHalfSize + uMargin);

    vec3 surface = swellSurface(vFlat, uDetail) + detailSurfaceLod(vFlat, uDetail) + rippleSurfaceLod(vFlat, uDetail);
    vec3 normal = normalize(vec3(-surface.y, 1.0, -surface.z));
    vec3 ray = refract(-uSunDir, normal, 1.0 / uRefractiveIndex);
    vec3 flatRay = refract(-uSunDir, vec3(0.0, 1.0, 0.0), 1.0 / uRefractiveIndex);
    // How far the waves push the light aside on its way down. The map keeps light at the place where it
    // entered, so that a point at any depth finds it by following the undisturbed ray back up.
    vec2 shift = ray.xz / max(-ray.y, 0.1) * (uFocus + surface.x) - flatRay.xz / -flatRay.y * uFocus;
    gl_Position = vec4((vFlat + shift - uCenter) / uHalfSize, 0.0, 1.0);
}
