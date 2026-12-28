#pragma once

#include "core/MeshData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>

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

struct IslandParams {
    float radius = 60.0f;
    float height = 22.0f;
    float baseDepth = 18.0f;
    unsigned seed = 1;
    int resolution = 96;
    float plateau = 0.0f; // the ground is level this far from the middle, for a lighthouse
};
struct Island {
    MeshData mesh;                                 // centred on the origin, waterline at y = 0
    std::function<float(float x, float z)> height; // local coordinates; -baseDepth outside the mesh
    float reach = 0.0f;                            // nothing of it is further from the origin
    std::shared_ptr<const struct IslandGrid> grid; // for reshapeIsland()
};
Island island(const IslandParams& params);

// What a track does to the ground of an island: hills that cover its tunnels and
// cuttings that keep the rest of it clear. Coordinates are those of the island, from above.
class GroundEdit {
public:
    // The new ground is the lower one of the two.
    struct Levels {
        float raised = 0.0f;
        float cut = 0.0f;
        float bed = 0.0f;     // distance from the edge of the level track bed; negative on it
        bool changed = false; // here or a short way off
    };
    using Line = std::array<glm::vec2, 2>;

    virtual ~GroundEdit() = default;
    // The ground may jump along these lines. The zones on both sides of one are different.
    virtual const std::vector<Line>& faces() const = 0;
    virtual std::uint32_t zone(const glm::vec2& p) const = 0; // of a point that is not on a face
    // natural is the ground without a track, zone tells which side of a face is asked for.
    virtual Levels levels(const glm::vec2& p, float natural, std::uint32_t zone) const = 0;
};
// The mesh of the island with those changes. Only triangles near them are built again.
MeshData reshapeIsland(const Island& island, const GroundEdit& edit);

// The cross-section of a railway tunnel and the rock around its portals. x is across
// the track, y is the height above the top of the rails.
struct TunnelShape {
    float halfWidth = 6.4f;
    float springing = 4.6f; // the walls end and the half circle of the vault begins
    float floor = -1.35f;
    float ring = 1.9f;      // least width of the rock beside the opening
    float parapet = 13.8f;  // top of the rock above the opening
    float shoulder = 4.2f;  // half the width of its level part; from there it falls towards the sides
    float rake = 1.0f;      // by this much per unit

    float crown() const { return springing + halfWidth; }
    float wallTop(float x) const { return parapet - rake * std::max(std::abs(x) - shoulder, 0.0f); }
};
// The ground around a portal, above the rails there: x across, z in front of the portal or, below 0, behind it.
using GroundAround = std::function<float(float x, float z)>;
// How far the rock face must reach to one side (-1 or 1) to disappear in the ground in front of it.
float portalReach(const TunnelShape& shape, const GroundAround& ground, float side);
// A rough rock face around the opening. Stands in the plane z = 0, faces +Z, continues into the ground
// and grows out of the hill behind it. roll turns the opening, but not the face, for a track that leans.
MeshData tunnelPortal(const TunnelShape& shape, float roll, const GroundAround& ground, unsigned seed);
// A pair of whale ribs over the track. The section is one of those that tunnelLining() takes.
struct RibSpot {
    glm::mat4 section{1.0f};
    glm::vec2 feet{0.0f}; // height of the ground on the left and on the right, above the rails
    float size = 1.0f;
    bool inside = false;  // of the tunnel: it lies against the wall
};
// The ribs and the spine that joins them, in the order of the spots.
MeshData whaleBones(const TunnelShape& shape, const std::vector<RibSpot>& spots);
// The inside of the tunnel through upright cross-sections (x across, y up, z along the track).
// uv are lengths along the track and up the wall, for Material::Cave. The colour of a vertex
// is the direction of u, made longer by the daylight that arrives there: 1 = dark, 2 = at the portal.
MeshData tunnelLining(const TunnelShape& shape, const std::vector<glm::mat4>& sections);
MeshData tunnelFloor(const TunnelShape& shape, const std::vector<glm::mat4>& sections);

// Dunes that rise up to about one unit above y, never below it. Open underneath.
MeshData seaFloor(float halfSize, float y, unsigned seed);

// coarse gives the same tree with far fewer triangles, for use at a distance.
constexpr int kPalmTrunkSteps = 7; // of the L-system, which replaces every symbol once per step
constexpr int kPalmLeafSteps = 6;
constexpr int kPalmSteps = kPalmTrunkSteps + 1 + kPalmLeafSteps; // the one in between makes the crown
struct PalmParams { float height = 14.0f; float lean = 0.25f; int fronds = 8; unsigned seed = 1; bool coarse = false; int steps = kPalmSteps; };
struct Palm {
    MeshData mesh;         // its uv says how the wind moves it, see wind.glsl
    glm::vec3 crown{0.0f}; // where the fronds begin
};
Palm palm(const PalmParams& params);               // L-system
struct LighthouseParams { float height = 30.0f; float radius = 4.0f; int stripes = 5; std::uint32_t paint = 0xDE3F33; }; // sRGB
glm::vec3 lighthouseLamp(const LighthouseParams& params); // centre of the lamp
MeshData lighthouse(const LighthouseParams& params);
// A pennant 1 unit long that points along +Z, on a pole from y = -1.1. The wind moves the cloth.
MeshData flag();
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
// The same head in parts, so that its face can move. Skull, jaw and brows turn with the head;
// the eye looks along +Z, the edge of a lid lies in the plane y = 0.
constexpr glm::vec3 kBossHinge{0.0f, 19.5f, -1.0f};   // of the lower jaw
constexpr glm::vec3 kBossEye{5.6f, 27.4f, 5.6f};      // and its mirror image
constexpr glm::vec3 kBossEyeAxis{0.35f, 0.0f, 1.0f};  // straight ahead for this eye
constexpr float kBossEyeRadius = 3.3f;
MeshData bossSkull(int level);
MeshData bossJaw(int level);
MeshData bossEye();
MeshData bossPupil();
MeshData bossLid();
MeshData bossBrow();
struct BossPose { // angles in radians
    float jaw = 0.0f;                  // 0 = shut
    float upperLid = 0.35f;            // where its edge is, above the middle of the eye
    float lowerLid = -0.85f;
    float frown = 0.45f;               // brows and lids lean towards the nose
    float brow = 0.0f;                 // height
    float pupil = 1.0f;                // width; 1 = a slit
    std::array<glm::vec2, 2> gaze{};   // of each eye: outwards and up
};
struct BossParts { // transforms in the coordinates of the head; the second eye is a mirror image
    glm::mat4 jaw{1.0f};
    std::array<glm::mat4, 2> eyes, pupils, upperLids, lowerLids, brows;
};
BossParts bossParts(const BossPose& pose);
MeshData targetRing();                             // where a bomb will land: radius 1, lies in the plane y = 0
MeshData vortexHeart();                            // about 8 units tall, faces +Z, origin in its middle
MeshData waterSpout();                             // from y = 0 to 1, to be stretched; turns around Y
MeshData barrel();                                 // flotsam, waterline at y = 0
MeshData planks();
MeshData lifebuoy();
MeshData treasure();                               // stands on y = 0
// A small sailing boat, waterline at y = 0. The sails are a part of their own: the wind blows them to +X, a
// mirror image is for the other side. Scaled down towards their foot they are reefed.
constexpr float kSailFoot = 5.265f;
constexpr float kBoatLength = 15.4f;
MeshData sailboat();
MeshData sails();
// A bell buoy, waterline at y = 0. The lamp on top is a part of its own, so that it can blink.
MeshData buoy();
MeshData buoyLamp();
// A flying fish of about 4 units, origin in the middle of its body. The right wing reaches along +X
// from the origin and turns around Z; the left one is its mirror image.
constexpr glm::vec3 kFishWing{0.45f, 0.2f, 0.3f};  // on the body
MeshData flyingFish();
MeshData flyingFishWing();
// Where a wing is on the body: side is -1 or 1, raise an angle, fold turns it back from 0 to 1 (along the body).
glm::mat4 fishWingPose(float side, float raise, float fold);
// Bonuses that float on the sea, about as large as treasure(), standing on y = 0.
MeshData repairKit();
MeshData spreadShot();
MeshData doubleScore();
MeshData bonusRing();                              // white hoop around them: radius 1, faces +Z
MeshData bullet();                                 // white tracer, flies along +Z

} // namespace models
