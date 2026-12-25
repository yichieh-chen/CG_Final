#pragma once

#include "world/World.h"

#include <functional>
#include <vector>

// The islands as gameplay sees them: heights and lighthouse towers.
class Terrain {
public:
    explicit Terrain(const std::vector<IslandSite>& sites);

    float height(float x, float z) const; // the sea floor away from the islands
    bool solid(const glm::vec3& p) const; // inside a hill or a lighthouse
    bool clearLine(const glm::vec3& from, const glm::vec3& to) const;

private:
    struct Island {
        glm::vec3 origin{0.0f};
        float reach = 0.0f;
        std::function<float(float, float)> height;
        float towerTop = 0.0f; // equal to the ground or lower: no lighthouse
        float towerRadius = 0.0f;
    };
    std::vector<Island> m_islands;
};
