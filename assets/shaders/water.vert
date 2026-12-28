#include "common.glsl"
#include "water_surface.glsl"
#include "whirlpool.glsl"
#include "water_wall.glsl"

out vec3 vWorld;
out vec2 vFlat; // before the shift: where the surface is looked up

uniform mat4 uViewProjection;
uniform int uGridCells;
uniform float uHalfSize;

// Grid spacing, see surfaceCoordinate() in Water.cpp.
uniform float uLinearPart;
uniform float uPower;
uniform float uHorizon; // how much further out than uHalfSize the last row of vertices lies

void main()
{
    ivec2 cell = ivec2(gl_VertexID % (uGridCells + 1), gl_VertexID / (uGridCells + 1));
    vec2 u = vec2(cell) / float(uGridCells) * 2.0 - 1.0;
    vec2 a = abs(u);
    vec2 xz = sign(u) * uHalfSize * (uLinearPart * a + (1.0 - uLinearPart) * pow(a, vec2(uPower)));
    vec2 cellSize = uHalfSize * 2.0 / float(uGridCells) * (uLinearPart + (1.0 - uLinearPart) * uPower * pow(a, vec2(uPower - 1.0)));
    float spacing = max(cellSize.x, cellSize.y);
    vec2 far = uSeaCenter + uHorizon * xz;
    xz = whirlpoolGrid(uSeaCenter + xz);

    Wall wall = wallAt(xz);
    float height = swellSurface(xz, spacing).x + detailSurfaceLod(xz, spacing).x + rippleSurfaceLod(xz, spacing).x
                 + whirlpoolSurface(xz).x + wallSurface(wall).x;
    vFlat = xz;
    xz += wallShift(wall);
    if (max(a.x, a.y) == 1.0) { // the outermost cells are a flat sea up to the horizon
        height = 0.0;
        vFlat = xz = far;
    }
    vWorld = vec3(xz.x, height, xz.y);
    gl_Position = uViewProjection * vec4(vWorld, 1.0);
}
