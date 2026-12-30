#pragma once

#include "render/RenderTypes.h"
#include "render/SampleMarks.h"
#include "render/StickerBook.h"
#include "world/Earthworks.h"
#include "world/TrackMesh.h"
#include "world/World.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>

struct WorldViewSettings {
    bool controlPoints = true;
    int selectedPoint = -1;
    int hoveredPoint = -1;
    float minPointSize = 0.0f;       // radius of a control point per unit of distance: a minimum on screen
    bool hideTrain = false;          // while riding, the locomotive would block the view
    bool onlooker = false;           // the camera watches the game from beside: no shell that flies past it may fill the picture
    bool adaptiveRails = true;
    bool samplePoints = false;       // where the curve is sampled for the rails
    bool compareSampling = false;    // the same number of points at even distances, with rails of their own
    int fewerSamples = 6;            // divides both numbers then, or the difference would be too small to see
    bool flatMarks = false;          // the overlay of the top view draws them instead
    int creatureDetail = 2;          // Loop subdivision steps, 0..3
    bool levelOfDetail = true;       // simpler palms at a distance from the eye
    glm::vec3 eye{0.0f};
    bool instancing = true;          // off: one draw call per tree, tie and rock, for comparison
    bool boats = true;               // and buoys
};

// Radius with which a control point is drawn. Picking uses it as well.
float controlPointRadius(const WorldViewSettings& settings, int index, const glm::vec3& position);

// Owns the meshes of a World and turns its current state into a RenderList.
class WorldRenderer {
public:
    explicit WorldRenderer(const World& world, const std::string& stickerFolder = {});

    // The list stays valid until the next call.
    const RenderList& build(const World& world, const WorldViewSettings& settings);

    StickerBook& stickerBook() { return m_stickerBook; }
    int railSamples() const { return static_cast<int>(m_railSamples.frames.size()); }
    const SampleMarks& sampleMarks() const { return m_marks; } // empty while they are hidden
    // Of the lighthouses that stand, valid after build().
    const std::vector<glm::vec3>& lamps() const { return m_lamps; }

private:
    struct InstanceGroup {
        Mesh mesh;
        std::vector<Instance> instances;
        Material material = Material::Plain;
        bool castShadow = true;
        bool sways = false;
        glm::vec3 crown{0.0f};
    };
    // The same trees in two levels of detail; each instance is in exactly one of them.
    struct PalmGroup {
        InstanceGroup nearby;
        InstanceGroup distant;
        std::vector<Instance> all;
        std::vector<char> isDistant;
    };

    // A tree or a rock where it stands without a track.
    struct Plant {
        size_t kind = 0;
        bool palm = false;
        glm::vec2 local{0.0f}; // on its island
        Instance instance;
        float raised = 0.0f;   // with the ground
        bool visible = true;
    };
    struct TunnelMeshes {
        Mesh rock; // around the portals
        Mesh bones;
        Mesh lining;
        Mesh floor;
    };

    void buildSites(const World& world);
    void rebuildTrack(const World& world, bool adaptive, int fewerSamples);
    void rebuildGround(const World& world, const TrackSamples& track, size_t site);
    void placePlants();
    void loadCreatures(int detail);
    void updateDetail(const glm::vec3& eye, bool enabled);
    void addGroup(const InstanceGroup& group, bool instancing);
    // Puts the instances in place and adds the group; the buffer stays as it is when nothing moved.
    void addMoving(InstanceGroup& group, std::vector<Instance>& instances, bool instancing);
    void addBuilt(const World& world);
    void addTrain(const World& world, const WorldViewSettings& settings);
    void addStickers(const World& world, const WorldViewSettings& settings);
    void addFlock(const World& world, bool instancing);
    void addBoats(const World& world, const WorldViewSettings& settings);

    RenderList m_list;
    Mesh m_seaFloor;
    std::vector<models::Island> m_islands;
    std::vector<Mesh> m_islandMeshes;
    std::vector<PalmGroup> m_palms;
    std::vector<InstanceGroup> m_rocks;
    InstanceGroup m_flags;
    std::vector<Mesh> m_lighthouses;
    std::vector<glm::mat4> m_lighthouseTransforms;
    std::vector<glm::vec3> m_lampPositions;
    std::vector<glm::vec3> m_lamps;
    std::vector<size_t> m_lighthouseSites; // the islands that they stand on
    std::vector<char> m_siteCleared;       // a track runs through the lighthouse of that island

    Mesh m_rails;
    CurveSamples m_railSamples;
    SampleMarks m_marks;
    Mesh m_supports;
    InstanceGroup m_ties;
    std::vector<std::optional<Earthworks>> m_works;   // per island, for the track in m_groundTrack
    std::vector<std::vector<TunnelMeshes>> m_tunnels; // per island
    std::vector<std::vector<Plant>> m_plants;         // per island
    Track m_groundTrack; // the one they were built for
    Mesh m_controlPoint;
    Mesh m_controlUp;

    Mesh m_locomotive;
    Mesh m_passengerCars[2];
    Mesh m_caboose;
    struct CutSticker {
        Sticker sticker; // that the mesh was cut for
        Mesh mesh;
    };
    StickerBook m_stickerBook;
    std::vector<CutSticker> m_stickers; // as many as in the world
    // Parts that every car has several of. The rods are drawn twice, once mirrored.
    enum TrainPart { kBogie, kWheelset, kDriveWheelset, kDriveFrame, kSideRod, kMainRod, kPistonRod, kRiderBody, kUpperArms, kForearms, kTrainParts };
    std::array<InstanceGroup, kTrainParts> m_trainParts;
    std::array<InstanceGroup, 3> m_gullParts; // body, inner wings, outer wings
    std::array<InstanceGroup, 4> m_boatParts; // hulls and sails of the boats, buoys and their lamps

    std::array<Mesh, static_cast<size_t>(ModelId::Count)> m_models;
    struct PropMesh {
        std::shared_ptr<const MeshData> data; // keeps its address from being used again
        Mesh mesh;
        int unused = 0;                       // pictures
    };
    std::unordered_map<const MeshData*, PropMesh> m_propMeshes;
    std::vector<Mesh> m_dynamic;
    std::map<std::shared_ptr<const MeshData>, Mesh> m_built;
    MarchingCubes m_inkSurface;
    Mesh m_ink;

    unsigned m_trackRevision = 0;
    float m_gapBegin = 0.0f;
    float m_gapEnd = 0.0f;
    bool m_adaptive = true;
    int m_fewerSamples = 1;
    int m_creatureDetail = -1;
};
