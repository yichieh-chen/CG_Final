#pragma once

#include "core/MeshData.h"

#include <array>
#include <functional>

// Procedural models. All face +Z with +Y up. Same parameters give the same mesh.
namespace models {

MeshData box(const glm::vec3& halfExtents, const glm::vec3& color);
MeshData sphere(float radius, int segments, const glm::vec3& color);
// Stands on y = 0.
MeshData cylinder(float bottomRadius, float topRadius, float height, int segments, const glm::vec3& color);
// Surface of revolution around +Y. Profile is (radius, y) from bottom to top; it
// may turn back down inside to make a hollow. Ends with a radius above 0 are capped,
// unless the profile is a loop.
MeshData lathe(const std::vector<glm::vec2>& profile, int segments, const glm::vec3& color);

// One level of Loop subdivision. Vertices are welded by position; boundaries stay fixed.
// Colours and uvs that differ on the two sides of an edge keep their sharp border.
MeshData loopSubdivide(const MeshData& mesh);

struct IslandParams { float radius = 60.0f; float height = 22.0f; float baseDepth = 18.0f; unsigned seed = 1; int resolution = 96; };
struct Island {
    MeshData mesh;                                 // centred on the origin, waterline at y = 0
    std::function<float(float x, float z)> height; // local coordinates; -baseDepth outside the mesh
};
Island island(const IslandParams& params);
// Dunes that rise up to about one unit above y, never below it. Open underneath.
MeshData seaFloor(float halfSize, float y, unsigned seed);

// coarse gives the same tree with far fewer triangles, for use at a distance.
struct PalmParams { float height = 14.0f; float lean = 0.25f; int fronds = 8; unsigned seed = 1; bool coarse = false; };
MeshData palm(const PalmParams& params);           // L-system
struct LighthouseParams { float height = 30.0f; float radius = 4.0f; int stripes = 5; };
glm::vec3 lighthouseLamp(const LighthouseParams& params); // centre of the lamp
MeshData lighthouse(const LighthouseParams& params);
// size is the radius; the origin is at the centre.
struct RockParams { float size = 4.0f; float roughness = 0.35f; unsigned seed = 1; };
MeshData rock(const RockParams& params);

// Train parts. Car bodies fit Train::kCarLength; origin on the rail plane.
constexpr glm::vec3 kFunnelTop{0.0f, 9.1f, 3.0f};
constexpr glm::vec3 kHeadlight{0.0f, 6.0f, 5.35f};       // front of the lens
MeshData locomotive();
constexpr std::array<glm::vec3, 6> kPassengerSeats{{     // rider() origins
    {-1.25f, 3.05f, 2.7f}, {1.25f, 3.05f, 2.7f}, {-1.25f, 3.05f, -0.1f},
    {1.25f, 3.05f, -0.1f}, {-1.25f, 3.05f, -2.9f}, {1.25f, 3.05f, -2.9f}}};
MeshData passengerCar(const glm::vec3& color);
constexpr glm::vec3 kCabooseTurret{0.0f, 7.45f, 1.9f};   // roof pad for turretBase()
MeshData caboose();
MeshData bogie();                                  // frame without wheels, origin on the rail plane
// Running gear for a 5 unit gauge. Wheels turn around X; the poses of all parts are in world/TrainParts.
constexpr float kWheelRadius = 0.92f;
constexpr float kBogieAxle = 1.15f;                // in front of and behind the middle of a bogie
constexpr float kDriveRadius = 1.25f;
constexpr std::array<float, 2> kDriveAxles{{-0.9f, -3.8f}}; // z on the locomotive
constexpr float kCrankRadius = 0.55f;
constexpr float kMainRodLength = 1.9f;
constexpr float kCylinderRise = 0.35f;             // axis of the cylinder above the axles
constexpr float kCylinderBack = 2.1f;              // z of its rear end
constexpr float kSideRodX = 3.2f;                  // mirrored on the other side
constexpr float kMainRodX = 3.42f;
MeshData wheelset();
MeshData driveWheelset();                          // cranks: right one up, left one forwards
MeshData driveFrame();                             // cylinders and guides, in the frame of the locomotive
MeshData sideRod();                                // the rods reach from the origin along +Z
MeshData mainRod();
MeshData pistonRod();                              // origin at the crosshead
// A seated rider in parts, origin at the hips. Both arms are one mesh because they move together:
// they point along +Z and turn around X.
constexpr glm::vec3 kRiderShoulder{0.0f, 1.15f, 0.05f}; // on the body
constexpr glm::vec3 kRiderElbow{0.0f, 0.0f, 0.66f};    // on the upper arms
MeshData riderBody();
MeshData riderUpperArms();
MeshData riderForearms();
constexpr glm::vec3 kTurretPivot{0.0f, 1.8f, 0.0f}; // where the barrel's origin goes on the base
constexpr glm::vec3 kMuzzle{0.0f, 0.0f, 4.0f};     // on the barrel
MeshData turretBase();
MeshData turretBarrel();                           // points along +Z, pitches around the origin
MeshData gunBarrels();                             // the bundle inside it, spins around +Z

// A gull in parts, about 8 units from tip to tip. The right wing reaches along +X and turns around Z.
constexpr glm::vec3 kGullShoulder{0.6f, 0.3f, 0.15f};  // on the body
constexpr glm::vec3 kGullWrist{1.9f, 0.0f, 0.0f};      // on the inner wing
MeshData gullBody();
MeshData gullInnerWing();
MeshData gullOuterWing();

// Enemies and pickups. level = number of subdivision steps from the control cage.
MeshData seaMonster(int level);                    // about 10 units tall, waterline at y = 0
MeshData bossHead(int level);                      // about 35 units tall
MeshData treasure();                               // stands on y = 0
MeshData buoy();                                   // waterline at y = 0
MeshData bullet();                                 // white tracer, flies along +Z

} // namespace models
