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

    float height(float x, float z) const; // the sea floor away from the islands
    bool solid(const glm::vec3& p) const; // inside a hill or a lighthouse
    bool clearLine(const glm::vec3& from, const glm::vec3& to) const;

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
    std::vector<Island> m_islands;
    unsigned m_trackRevision = 0;
};
