#pragma once

#include "render/RenderTypes.h"
#include "world/TrackMesh.h"
#include "world/World.h"

#include <array>

struct WorldViewSettings {
    bool controlPoints = true;
    int selectedPoint = -1;
    int hoveredPoint = -1;
    float minPointSize = 0.0f;       // radius of a control point per unit of distance: a minimum on screen
    bool hideTrain = false;          // while riding, the locomotive would block the view
    bool adaptiveRails = true;
    int creatureDetail = 2;          // Loop subdivision steps, 0..3
    bool levelOfDetail = true;       // simpler palms at a distance from the eye
    glm::vec3 eye{0.0f};
    bool instancing = true;          // off: one draw call per tree, tie and rock, for comparison
};

// Radius with which a control point is drawn. Picking uses it as well.
float controlPointRadius(const WorldViewSettings& settings, int index, const glm::vec3& position);

// Owns the meshes of a World and turns its current state into a RenderList.
class WorldRenderer {
public:
    explicit WorldRenderer(const World& world);

    // The list stays valid until the next call.
    const RenderList& build(const World& world, const WorldViewSettings& settings);

    int railFrames() const { return m_railFrames; }

private:
    struct InstanceGroup {
        Mesh mesh;
        std::vector<Instance> instances;
        Material material = Material::Plain;
    };
    // The same trees in two levels of detail; each instance is in exactly one of them.
    struct PalmGroup {
        InstanceGroup nearby;
        InstanceGroup distant;
        std::vector<Instance> all;
        std::vector<char> isDistant;
    };

    void buildSites(const World& world);
    void rebuildTrack(const World& world, bool adaptive);
    void rebuildTunnels(const World& world, size_t site);
    void loadCreatures(int detail);
    void updateDetail(const glm::vec3& eye, bool enabled);
    void addGroup(const InstanceGroup& group, bool instancing);

    RenderList m_list;
    Mesh m_seaFloor;
    std::vector<models::Island> m_islands;
    std::vector<Mesh> m_islandMeshes;
    std::vector<PalmGroup> m_palms;
    std::vector<InstanceGroup> m_rocks;
    std::vector<Mesh> m_lighthouses;
    std::vector<glm::mat4> m_lighthouseTransforms;
    Mesh m_lamp;
    std::vector<glm::vec3> m_lampPositions;

    Mesh m_rails;
    Mesh m_supports;
    InstanceGroup m_ties;
    std::vector<std::vector<Mesh>> m_tunnels; // per island
    Track m_tunnelTrack; // the one they were built for
    Mesh m_controlPoint;
    Mesh m_controlUp;

    Mesh m_locomotive;
    Mesh m_passengerCars[2];
    Mesh m_caboose;
    Mesh m_bogie;
    std::array<Mesh, 5> m_riders; // hands down to hands up
    float m_hands = 0.0f;
    float m_lastTime = 0.0f;

    std::array<Mesh, static_cast<size_t>(ModelId::Count)> m_models;
    std::vector<Mesh> m_dynamic;

    unsigned m_trackRevision = 0;
    float m_gapBegin = 0.0f;
    float m_gapEnd = 0.0f;
    bool m_adaptive = true;
    int m_creatureDetail = -1;
    int m_railFrames = 0;
};
