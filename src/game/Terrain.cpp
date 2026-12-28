#include "game/Terrain.h"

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
        island.natural = models::island(site.params);
        island.natural.mesh = MeshData();
        island.lighthouse = site.lighthouseHeight;
        if (site.lighthouseHeight > 0.0f) {
            island.towerTop = site.position.y + island.height(0.0f, 0.0f) + site.lighthouseHeight;
            island.towerRadius = 0.13f * site.lighthouseHeight;
        }
        m_islands.push_back(island);
    }
}

void Terrain::follow(const Track& track)
{
    if (track.revision() == m_trackRevision)
        return;
    m_trackRevision = track.revision();
    const TrackSamples samples(track);
    m_trackLength = track.length();
    m_tunnels.clear();
    for (Island& island : m_islands) {
        island.works.emplace(samples, island.natural, island.origin);
        for (const Earthworks::Tunnel& tunnel : island.works->tunnels()) {
            const float begin = static_cast<float>(tunnel.first) * samples.spacing;
            m_tunnels.push_back({begin, begin + static_cast<float>(tunnel.count - 1) * samples.spacing});
        }
        const bool stands = island.lighthouse > 0.0f && island.works->leavesLighthouse(island.lighthouse);
        island.towerTop = stands ? island.origin.y + island.natural.height(0.0f, 0.0f) + island.lighthouse : kFloor;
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
    return std::any_of(m_buildings.begin(), m_buildings.end(), [&p](const Building& b) { return p.y < b.height && glm::distance(glm::vec2(p.x, p.z), b.at) < b.radius; });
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

float Terrain::inTunnel(float s, float before, float after, float ramp) const
{
    float most = 0.0f;
    for (const Tunnel& tunnel : m_tunnels) {
        const float middle = 0.5f * (tunnel.begin - before + tunnel.end + after);
        const float half = tunnel.end + after - middle;
        if (half + ramp > 0.25f * m_trackLength) // a tiny loop leaves no room to go in and out
            continue;
        const float outside = std::abs(std::remainder(s - middle, m_trackLength)) - half;
        most = std::max(most, 1.0f - glm::smoothstep(0.0f, ramp, outside));
    }
    return most;
}
