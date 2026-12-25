#include "game/Terrain.h"

#include "core/Models.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kFloor = -18.0f;

} // namespace

Terrain::Terrain(const std::vector<IslandSite>& sites)
{
    for (const IslandSite& site : sites) {
        Island island;
        island.origin = site.position;
        island.reach = 1.6f * site.params.radius; // the slope continues under water
        island.height = models::island(site.params).height;
        if (site.lighthouseHeight > 0.0f) {
            island.towerTop = site.position.y + island.height(0.0f, 0.0f) + site.lighthouseHeight;
            island.towerRadius = 0.13f * site.lighthouseHeight;
        }
        m_islands.push_back(island);
    }
}

float Terrain::height(float x, float z) const
{
    float highest = kFloor;
    for (const Island& island : m_islands) {
        const float dx = x - island.origin.x;
        const float dz = z - island.origin.z;
        if (std::abs(dx) < island.reach && std::abs(dz) < island.reach)
            highest = std::max(highest, island.origin.y + island.height(dx, dz));
    }
    return highest;
}

bool Terrain::solid(const glm::vec3& p) const
{
    if (p.y < height(p.x, p.z))
        return true;
    for (const Island& island : m_islands) {
        const glm::vec2 d(p.x - island.origin.x, p.z - island.origin.z);
        if (p.y < island.towerTop && glm::dot(d, d) < island.towerRadius * island.towerRadius)
            return true;
    }
    return false;
}

bool Terrain::clearLine(const glm::vec3& from, const glm::vec3& to) const
{
    const int steps = std::max(1, static_cast<int>(glm::distance(from, to) / 3.0f));
    for (int i = 1; i < steps; ++i) {
        if (solid(glm::mix(from, to, static_cast<float>(i) / static_cast<float>(steps))))
            return false;
    }
    return true;
}
