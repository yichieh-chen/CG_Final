#pragma once

#include "core/MeshData.h"

#include <functional>

// Procedural models. All face +Z with +Y up. Same parameters give the same mesh.
namespace models {

MeshData box(const glm::vec3& halfExtents, const glm::vec3& color);
MeshData sphere(float radius, int segments, const glm::vec3& color);
MeshData cylinder(float bottomRadius, float topRadius, float height, int segments, const glm::vec3& color);
// Surface of revolution around +Y. Profile is (radius, y) from bottom to top.
MeshData lathe(const std::vector<glm::vec2>& profile, int segments, const glm::vec3& color);

// One level of Loop subdivision. Vertices are welded by position; boundaries stay fixed.
MeshData loopSubdivide(const MeshData& mesh);

struct IslandParams { float radius = 60.0f; float height = 22.0f; float baseDepth = 18.0f; unsigned seed = 1; int resolution = 96; };
struct Island {
    MeshData mesh;                                 // centred on the origin, waterline at y = 0
    std::function<float(float x, float z)> height; // local coordinates
};
Island island(const IslandParams& params);
MeshData seaFloor(float halfSize, float y, unsigned seed);

struct PalmParams { float height = 14.0f; float lean = 0.25f; int fronds = 8; unsigned seed = 1; };
MeshData palm(const PalmParams& params);           // L-system
struct LighthouseParams { float height = 30.0f; float radius = 4.0f; int stripes = 5; };
MeshData lighthouse(const LighthouseParams& params);
struct RockParams { float size = 4.0f; float roughness = 0.35f; unsigned seed = 1; };
MeshData rock(const RockParams& params);

// Train parts. Car bodies fit Train::kCarLength; origin on the rail plane.
MeshData locomotive();
MeshData passengerCar(const glm::vec3& color);
MeshData caboose();
MeshData bogie();                                  // wheels for a 5 unit gauge, origin on the rail plane
MeshData rider(float handsUp);                     // 0 = hands down, 1 = hands up
MeshData turretBase();
MeshData turretBarrel();                           // points along +Z from the origin

// Enemies and pickups. level = number of subdivision steps from the control cage.
MeshData seaMonster(int level);                    // about 10 units tall, waterline at y = 0
MeshData bossHead(int level);                      // about 35 units tall
MeshData treasure();
MeshData buoy();
MeshData cannonball();

} // namespace models
