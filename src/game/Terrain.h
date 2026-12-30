#pragma once

#include "core/Models.h"
#include "world/Earthworks.h"
#include "world/World.h"

#include <optional>
#include <vector>

// The islands as gameplay sees them: heights and lighthouse towers.
class Terrain {
public:
    explicit Terrain(const std::vector<IslandSite>& sites);
    void follow(const Track& track); // to be called after every edit: its tunnels and cuttings change the hills

    void build(const std::vector<Building>& buildings) { m_buildings = buildings; } // they are solid as well

    float height(float x, float z) const; // the sea floor away from the islands
    bool solid(const glm::vec3& p) const; // inside a hill or a lighthouse
    bool clearLine(const glm::vec3& from, const glm::vec3& to) const;
    // 1 on the track from `before` units in front of a tunnel to `after` units behind it, and down to
    // 0 within the length of the ramp on both sides.
    float inTunnel(float s, float before, float after, float ramp) const;

private:
    struct Island {
        glm::vec3 origin{0.0f};
        float reach = 0.0f;
        models::Island natural; // without its mesh
        std::optional<Earthworks> works;
        float lighthouse = 0.0f; // height; 0 = none
        float towerTop = 0.0f;   // low where there is no lighthouse
        float towerRadius = 0.0f;

        float height(float x, float z) const { return works ? works->height({x, z}) : natural.height(x, z); }
    };
    struct Tunnel { // as arc lengths of the track
        float begin = 0.0f;
        float end = 0.0f;
    };
    std::vector<Island> m_islands;
    std::vector<Tunnel> m_tunnels;
    std::vector<Building> m_buildings;
    float m_trackLength = 1.0f;
    unsigned m_trackRevision = 0;
};
