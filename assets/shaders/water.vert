#include "water_surface.glsl"

out vec3 vWorld;

uniform mat4 uViewProjection;
uniform int uGridCells;
uniform float uHalfSize;

// Cells grow slowly near the origin, where the track is, and fast towards the horizon.
const float LINEAR_PART = 0.34;
const float POWER = 6.0;

void main()
{
    ivec2 cell = ivec2(gl_VertexID % (uGridCells + 1), gl_VertexID / (uGridCells + 1));
    vec2 u = vec2(cell) / float(uGridCells) * 2.0 - 1.0;
    vec2 a = abs(u);
    vec2 xz = sign(u) * uHalfSize * (LINEAR_PART * a + (1.0 - LINEAR_PART) * pow(a, vec2(POWER)));
    vec2 cellSize = uHalfSize * 2.0 / float(uGridCells) * (LINEAR_PART + (1.0 - LINEAR_PART) * POWER * pow(a, vec2(POWER - 1.0)));
    float spacing = max(cellSize.x, cellSize.y);

    float height = swellSurface(xz, spacing).x + detailSurfaceLod(xz, spacing).x + rippleSurfaceLod(xz, spacing).x;
    vWorld = vec3(xz.x, height, xz.y);
    gl_Position = uViewProjection * vec4(vWorld, 1.0);
}
