#pragma once

#include "core/Models.h"
#include "world/Track.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// Even samples of a track, taken once and shared by the islands.
struct TrackSamples {
    explicit TrackSamples(const Track& track);

    std::vector<Frame> frames; // of the closed track; the first is not repeated
    float spacing = 0.0f;
};

// Cross-section of a tunnel at a track frame. It stands upright also where the track
// climbs, and is stretched there, so that the train keeps its room.
glm::mat4 tunnelSection(const Frame& frame);

// What one island needs so that a track can run through it: tunnels where the hill is
// high enough, with ground added where their cover would be thin, and cuttings elsewhere.
// Ground coordinates are relative to the origin of the island.
class Earthworks : public models::GroundEdit {
public:
    struct Portal {
        glm::vec3 position{0.0f}; // on the rail plane, relative to the island
        glm::vec2 out{0.0f};      // away from the hill, seen from above
        glm::vec2 right{0.0f};
        float roll = 0.0f;
        float stretch = 1.0f;     // of heights

        glm::mat4 matrix() const; // from the coordinates of models::tunnelPortal() to the island
    };
    struct Tunnel {
        size_t first = 0; // sample index
        size_t count = 0; // of samples, both ends included
        std::array<Portal, 2> portals;
    };

    Earthworks(const TrackSamples& track, const models::Island& island, const glm::vec3& origin);

    const std::vector<Tunnel>& tunnels() const { return m_tunnels; }
    const models::TunnelShape& shape() const { return m_shape; }
    std::vector<glm::mat4> sections(const Tunnel& tunnel) const; // relative to the island
    // Where the whale ribs stand: along the tunnel, and in front of both portals as far as there is ground.
    std::vector<models::RibSpot> ribs(const Tunnel& tunnel) const;

    float height(const glm::vec2& p) const; // of the new ground
    // Whether something of this size can stand on the ground there without reaching into the track.
    bool leavesRoom(const glm::vec2& p, float size, float top) const;
    bool leavesLighthouse(float towerHeight) const { return leavesRoom(glm::vec2(0.0f), 0.13f * towerHeight, 1.2f * towerHeight); }
    float groundAround(const Portal& portal, float x, float z) const; // see models::GroundAround

    const std::vector<Line>& faces() const override { return m_faces; }
    std::uint32_t zone(const glm::vec2& p) const override; // a bit for every portal that it is behind
    Levels levels(const glm::vec2& p, float natural, std::uint32_t zone) const override;

private:
    struct Sample {
        glm::vec3 position{0.0f};
        glm::vec2 heading{0.0f};
        float bed = 0.0f;     // the ground has to stay below this
        float half = 0.0f;    // half the width of the bed
        float cover = 0.0f;   // natural ground above the rails
        float top = 0.0f;     // of the hill over a tunnel
        int portal = -1;      // index of the portal that this open stretch leads to
        bool nearby = false;  // close enough to matter for this island
        bool regular = false; // level and upright enough for a tunnel
        bool tunnel = false;  // from this sample to the next
        bool buried = false;  // the ground reaches the bed here
    };

    // The track between two samples, seen from above, with what levels() needs of it.
    struct Stretch {
        size_t first = 0; // sample index
        glm::vec2 from{0.0f};
        glm::vec2 along{0.0f};
        float perLength2 = 0.0f;
        glm::vec2 level{0.0f}; // at both ends: of the bed, or of the hill over a tunnel
        glm::vec2 half{0.0f};  // width of the bed at both ends
        std::uint32_t hidden = 0; // in this zone: it lies in front of that portal
        bool buried = false;

        glm::vec2 nearest(const glm::vec2& p) const; // fraction of the stretch and squared distance from it
        glm::vec2 cutting(const glm::vec2& p) const; // height of its cutting and distance from the edge of the bed
    };

    void readTrack(const TrackSamples& track, const glm::vec3& origin);
    void findTunnels();
    void addPortal(size_t sample, bool atBegin);
    void collectStretches();
    bool blocked(size_t sample) const; // another part of the track runs where the hill would be
    bool isBehind(size_t portal, const glm::vec2& p) const;
    bool ribFits(size_t sample, models::RibSpot& spot) const; // on open track; fills in its feet
    Levels levelsAt(const glm::vec2& p, std::uint32_t zone) const;
    float wallOf(size_t portal, float x) const; // height of the ground just behind it, at most
    const Portal& portal(size_t index) const { return m_tunnels[index / 2].portals[index % 2]; }
    const std::vector<Stretch>& cellAt(const glm::vec2& p) const;
    size_t next(size_t i) const { return i + 1 < m_samples.size() ? i + 1 : 0; }

    models::TunnelShape m_shape;
    std::function<float(float x, float z)> m_natural; // height without the track
    float m_reach = 0.0f;                             // of the island
    float m_spacing = 0.0f;
    std::vector<Sample> m_samples;
    std::vector<Frame> m_frames; // relative to the island
    std::vector<Tunnel> m_tunnels;
    std::vector<Line> m_faces;

    std::vector<std::vector<Stretch>> m_vaults; // per tunnel
    // Open stretches that come near each square of the map.
    static constexpr float kCell = 8.0f;
    int m_cells = 0; // per side
    std::vector<std::vector<Stretch>> m_open;
    std::vector<Stretch> m_none;
};
