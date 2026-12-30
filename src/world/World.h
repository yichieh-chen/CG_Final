#pragma once

#include "core/MarchingCubes.h"
#include "core/Models.h"
#include "world/Boats.h"
#include "world/Flock.h"
#include "world/Stickers.h"
#include "world/Track.h"
#include "world/Train.h"
#include "world/Weather.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

constexpr float kWidestLighthouse = 0.13f;

struct IslandSite {
    glm::vec3 position{0.0f};
    models::IslandParams params;
    float lighthouseHeight = 0.0f; // 0 = none
    float lighthouseRadius = 0.0f; // at most kWidestLighthouse of the height: so much room the tracks leave it
    int lighthouseStripes = 5;
    std::uint32_t lighthousePaint = 0xDE3F33;
    int palms = 0;
    int rocks = 0;

    models::LighthouseParams lighthouse() const { return {lighthouseHeight, lighthouseRadius, lighthouseStripes, lighthousePaint}; }
};

// Something large that a game mode has put into the sea.
struct Building {
    glm::vec2 at{0.0f};
    float reach = 28.0f;  // no creature, bomb or bonus comes closer to its middle
    float radius = 0.0f;  // of what stops bullets and looks
    float height = 0.0f;
};

// Meshes that gameplay may place without knowing about rendering.
enum class ModelId {
    SeaMonster, FlyingFish, FlyingFishWing,
    BossHead, BossJaw, BossEye, BossPupil, BossLid, BossBrow, TargetRing,
    Treasure, RepairKit, SpreadShot, DoubleScore, BonusRing, Bullet, TurretBase, TurretBarrel, GunBarrels, Marker,
    VortexHeart, WaterSpout, Barrel, Planks, Lifebuoy,
    Count
};

struct Prop {
    ModelId model = ModelId::Marker;
    glm::mat4 transform{1.0f};
    glm::vec4 tint{1.0f};
    float dissolve = 0.0f; // 0 = intact, 1 = gone
    bool emissive = false;
    std::shared_ptr<const MeshData> mesh; // instead of the model; must not change while it is in use
    bool creature = false; // with a mesh: gets a line of light along its edges after sunset
};

// A model that is made on the spot, such as the exhibits of the guided tour. It is uploaded again only
// when the mesh is another one.
struct BuiltModel {
    enum class Surface { Plain, Ground, Rock, Palm };

    std::shared_ptr<const MeshData> mesh;
    glm::mat4 transform{1.0f};
    Surface surface = Surface::Plain;
    glm::vec3 crown{0.0f}; // of a palm, see models::Palm
};

// Everything that exists in the scene, without any drawing.
struct World {
    World();

    Track track;
    Train train;
    std::vector<Sticker> stickers; // on the train; the later ones lie on top
    Flock flock;
    Boats boats;
    Weather weather;
    std::vector<IslandSite> sites;
    glm::vec3 sunDirection{0.0f, 1.0f, 0.0f}; // towards the sun
    float time = 0.0f;
    glm::vec2 seaCenter{0.0f}; // where Water::moveTo() has put it

    std::vector<Building> buildings; // empty but in the last battle of the park

    // Rebuilt by the active game mode every step.
    std::vector<Prop> props;
    std::vector<MeshData> dynamicMeshes; // world space, for example tentacles
    std::vector<BuiltModel> built;
    float bossRage = 0.0f;               // 0..2; colours the skin of the boss
    std::vector<Metaball> ink;           // drawn as one implicit surface

    // Stretch of track that is broken, as arc lengths; empty when begin == end.
    float gapBegin = 0.0f;
    float gapEnd = 0.0f;

    void loadStartTrack(); // the scenic default in assets/tracks/archipelago.txt
};
